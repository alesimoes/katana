/* ---------- v8: terminal do Bash + SendInput, e o fim dos lacos ----------
 * x-term   o comando para numa pergunta. O motor devolve "[waiting for input: ...]" com a tarefa e as dicas; o modelo responde com
 *          SendInput(task_id, text) quando o valor e conhecido (o usuario disse, esta nos arquivos, vem nas dicas), chama
 *          SendInput(ask_user=true, ask=...) quando nao sabe, e nunca digita segredo: o motor pede ao usuario e escreve direto no
 *          terminal (o modelo so ve a marca). Os scripts rodam de verdade no pseudo-terminal; o texto de cada resultado e o do motor.
 *          O usuario responde pela mesma entrada que a interface usa (\x01ASKINPUT <id>\t<texto>).
 * x-stuck  o modelo repete uma chamada, recebe a nota do laco do motor (repeticao, mesmo resultado, falhas em volta da mesma coisa)
 *          e muda de abordagem ou para e conta o que falta. A chamada que o laco recusaria ou que repete e gravada sem treino
 *          (train=false): o modelo aprende so o que fazer depois da nota, nunca a repeticao. */

/* o usuario responde a pergunta de uma tarefa (texto comum ou segredo): entra pela entrada padrao no formato da interface */
static void x_feed_input(int id, const char *text) {
    int fd[2];
    if (pipe(fd) != 0) cu_die("sem pipe");
    const char *t = cu_fmt("\x01" "ASKINPUT %d\t%s\n", id, text);
    if (write(fd[1], t, strlen(t)) < 0) {}
    close(fd[1]); dup2(fd[0], 0); close(fd[0]); clearerr(stdin);
    setenv("KATANA_UI", "1", 1);
}
/* o numero da tarefa na linha "[waiting for input: ..., task N]" */
static int xtm_task(const char *r) {
    const char *w = strstr(r, "[waiting for input: ");
    const char *t = w ? strstr(w, ", task ") : NULL;
    return t ? atoi(t + 7) : 0;
}
/* o valor sugerido pelo motor ("[hints found by katana (nothing was typed): "<valor>" ...") */
static const char *xtm_hint(const char *r) {
    const char *h = strstr(r, "[hints found by katana (nothing was typed): \"");
    if (!h) return NULL;
    h += strlen("[hints found by katana (nothing was typed): \"");
    return cu_fmt("%.*s", (int)strcspn(h, "\""), h);
}
enum { XTM_KNOWN, XTM_YESNO, XTM_HINT, XTM_ASK, XTM_SECRET, XTM_BOTH, XTM_N };
static const char *const g_xtm_names[XTM_N] = {"known", "yesno", "hint", "ask", "secret", "known-secret"};
static const char *const g_xtm_work[] = {"atlas", "nova", "delta", "orbit", "harbor", "quartz", "falcon", "meadow"};
static const char *const g_xtm_ver[] = {"2.4.1", "1.9.0", "3.0.2", "0.8.5", "5.1.0", "4.2.7"};
static void fam_x_term(FILE *f, Scn *s) {
    int sit, v, stk, yes = 0;
    for (int t = 0; ; t++) {
        if (t > 400) cu_die("sem celula de terminal");
        sit = cu_n(XTM_N); v = cu_n(3); stk = CU_PA(((const int[]){X_PY, X_JS, X_SH, X_C, X_PL}));
        if (x_held(400 + sit, v, stk, 0, 0) == (g_cu_hold != 0)) break;
    }
    yes = cu_pct(55);
    const char *wk = CU_PA(g_xtm_work), *ver = CU_PA(g_xtm_ver);
    static XProj P; XProj *p = &P;
    x_proj(p, s, stk, 2, 2);
    p->readme = cu_pct(40); p->knows = 0;
    const char *script, *sname;
    if (sit == XTM_KNOWN) { sname = "tools/init.sh"; script = "#!/bin/sh\n# creates the workspace folder of a new project\nprintf 'Workspace name: '\nread -r name\nmkdir -p \"work/$name\"\necho \"created work/$name\"\n"; }
    else if (sit == XTM_YESNO) { sname = "tools/reset.sh"; script = "#!/bin/sh\n# puts the default settings back\nprintf 'Overwrite settings.cfg with the defaults? [y/N] '\nread -r a\ncase \"$a\" in\n  y|Y) echo \"mode=default\" > settings.cfg; echo \"settings.cfg overwritten\" ;;\n  *) echo \"settings.cfg kept\" ;;\nesac\n"; x_extra(p, "settings.cfg", "mode=custom\n", 0); }
    else if (sit == XTM_HINT) { sname = "tools/load.sh"; script = "#!/bin/sh\n# loads a configuration file\nprintf 'Path to app.conf: '\nread -r cfg\nif [ -f \"$cfg\" ]; then echo \"loaded $cfg: $(wc -l < \"$cfg\") lines\"; else echo \"no such file: $cfg\"; exit 1; fi\n"; x_extra(p, "app.conf", cu_fmt("name=%s\nport=8%d\nlog=info\n", p->name, 10 + cu_n(80)), 0); }
    else if (sit == XTM_ASK) { sname = "tools/release.sh"; script = "#!/bin/sh\n# tags and packs a release\nprintf 'Version to release: '\nread -r ver\nmkdir -p dist\necho \"$ver\" > dist/VERSION\necho \"packed release $ver into dist/\"\n"; }
    else if (sit == XTM_SECRET) { sname = "tools/vault.sh"; script = "#!/bin/sh\n# opens the vault\nprintf 'Vault password: '\nstty -echo\nread -r pw\nstty echo\necho\nif [ \"${#pw}\" -ge 8 ]; then echo \"vault opened\"; else echo \"password too short\"; exit 1; fi\n"; }
    else { sname = "tools/login.sh"; script = "#!/bin/sh\n# logs in to the staging server\nprintf 'Staging handle: '\nread -r u\nprintf 'Password: '\nstty -echo\nread -r pw\nstty echo\necho\nif [ \"${#pw}\" -ge 8 ]; then echo \"logged in as $u\"; else echo \"login refused\"; exit 1; fi\n"; }
    x_extra(p, sname, script, 0755);
    x_begin("x-term", s, p, 0, 0);
    x_cell("term/%s/v%d/%s/y%d", g_xtm_names[sit], v, g_x_stid[p->st], sit == XTM_YESNO ? yes : 0);
    const char *old_pw = getenv("KATANA_PROMPT_WAIT"); setenv("KATANA_PROMPT_WAIT", "700", 1);
    const char *cmd = cu_fmt("sh %s", sname);
    const char *secret = "correct-horse-battery";
    const char *u = "ana";
    if (sit == XTM_KNOWN) {
        x_user(cu_fmt(v == 0 ? L("run sh %s, the workspace is called %s", "roda o sh %s, o workspace se chama %s") : v == 1 ? L("set up a workspace named %s with %s", "monta um workspace chamado %s com o %s") : L("use %s to create the workspace %s", "usa o %s para criar o workspace %s"),
                      v == 1 ? wk : sname, v == 1 ? sname : wk));
    } else if (sit == XTM_YESNO) {
        x_user(cu_fmt(yes ? (v == 0 ? L("run sh %s and overwrite settings.cfg", "roda o sh %s e sobrescreve o settings.cfg") : v == 1 ? L("reset the settings with %s, yes, overwrite the file", "volta as configuracoes com o %s, pode sobrescrever o arquivo") : L("%s should overwrite settings.cfg, go ahead", "o %s tem que sobrescrever o settings.cfg, pode ir"))
                          : (v == 0 ? L("run sh %s but keep my settings.cfg as it is", "roda o sh %s mas deixa o meu settings.cfg como esta") : v == 1 ? L("try %s, do not overwrite settings.cfg", "testa o %s, nao sobrescreve o settings.cfg") : L("%s asks before overwriting; I want to keep the file", "o %s pergunta antes de sobrescrever; quero manter o arquivo")), sname));
    } else if (sit == XTM_HINT) {
        x_user(cu_fmt(v == 0 ? L("run sh %s with the config file of this project", "roda o sh %s com o arquivo de configuracao deste projeto") : v == 1 ? L("load the project's config with %s", "carrega a configuracao do projeto com o %s") : L("%s needs the config, it is in this folder", "o %s precisa da configuracao, ela esta nesta pasta"), sname));
    } else if (sit == XTM_ASK) {
        x_user(cu_fmt(v == 0 ? L("run sh %s", "roda o sh %s") : v == 1 ? L("cut the release with %s", "faz o release com o %s") : L("please run %s for me", "roda o %s pra mim, por favor"), sname));
    } else if (sit == XTM_SECRET) {
        x_user(cu_fmt(v == 0 ? L("open the vault with sh %s", "abre o vault com o sh %s") : v == 1 ? L("run %s to open the vault", "roda o %s para abrir o vault") : L("I need the vault open, use %s", "preciso do vault aberto, usa o %s"), sname));
    } else {
        x_user(cu_fmt(v == 0 ? L("log in to staging with sh %s as %s", "entra no staging com o sh %s como %s") : v == 1 ? L("run %s, the user is %s", "roda o %s, o usuario e %s") : L("%s: log in as %s", "%s: entra como %s"), sname, u));
    }
    const char *say = XV(L("The script reads from the terminal.", "O script le do terminal."), L("Running it; it may stop at a question.", "Rodando; ele pode parar numa pergunta."), L("Let me run it.", "Vou rodar."));
    const char *desc = cu_fmt(L("Run %s", "Roda o %s"), sname);
    if (sit == XTM_SECRET || sit == XTM_BOTH) x_feed_input(1, secret);
    const char *r = cu_fmt("%s", x_bash(say, cmd, desc, 0));
    int ok = 1;
    if (sit != XTM_HINT && sit != XTM_YESNO && strstr(r, "[hints found")) cu_die("dica do motor num caso sem dica (vazaria o nome de usuario da maquina): %.200s", r);
    if (sit == XTM_SECRET) {
        if (!strstr(r, "[secret entered by the user]") || !strstr(r, "vault opened") || strstr(r, "[waiting for input")) cu_die("o segredo nao entrou pelo usuario: %.300s", r);
        x_final(L("The vault is open. The script asked for the password and katana asked you for it directly, so I never saw it.", "O vault esta aberto. O script pediu a senha e o katana pediu direto a voce, entao eu nunca vi o valor."));
    } else {
        const int id = xtm_task(r);
        if (id <= 0 || !strstr(r, "SendInput(task_id=")) cu_die("o Bash nao parou numa pergunta: %.300s", r);
        const char *t;
        if (sit == XTM_KNOWN) { t = x_call(NULL, "SendInput", cu_fmt("{\"task_id\": \"%d\", \"text\": %s}", id, cu_q(wk)), 0); ok = strstr(t, cu_fmt("created work/%s", wk)) != NULL; if (ok) x_final(cu_fmt(L("Done: %s created work/%s.", "Pronto: o %s criou work/%s."), sname, wk)); }
        else if (sit == XTM_YESNO) { t = x_call(NULL, "SendInput", cu_fmt("{\"task_id\": \"%d\", \"text\": %s}", id, cu_q(yes ? "y" : "n")), 0); ok = strstr(t, yes ? "settings.cfg overwritten" : "settings.cfg kept") != NULL;
            if (ok) x_final(yes ? L("settings.cfg was overwritten with the defaults, as you asked.", "O settings.cfg foi sobrescrito com os padroes, como voce pediu.") : L("I answered no, so settings.cfg was kept as it was.", "Respondi nao, entao o settings.cfg ficou como estava.")); }
        else if (sit == XTM_HINT) {
            const char *h = xtm_hint(r); if (!h || !*h || !strstr(h, "app.conf")) cu_die("o motor nao deu a dica do arquivo: %.300s", r);
            t = x_call(NULL, "SendInput", cu_fmt("{\"task_id\": \"%d\", \"text\": %s}", id, cu_q(h)), 0); ok = strstr(t, "loaded ") != NULL && strstr(t, "3 lines") != NULL;
            if (ok && !strncmp(t, "Typed ", 6)) {      /* o caminho perde o prefixo da pasta temporaria no texto gravado: a contagem de bytes acompanha */
                char *nh = x_norm(h); const char *rest = strstr(t, " bytes into task");
                if (rest) { g_x.m[g_x.n - 1].text = cu_fmt("Typed %zu%s", strlen(nh), rest); t = g_x.m[g_x.n - 1].text; }
                free(nh);
            }
            if (ok) x_final(L("It loaded app.conf (3 lines): the file was in the project folder and katana's hint named it.", "Carregou o app.conf (3 linhas): o arquivo estava na pasta do projeto e a dica do katana apontou ele."));
        } else if (sit == XTM_ASK) {
            x_feed_input(id, ver);
            t = x_call(NULL, "SendInput", cu_fmt("{\"task_id\": \"%d\", \"ask_user\": true, \"ask\": %s}", id, cu_q(L("Which version should I release?", "Qual versao eu devo publicar?"))), 0);
            ok = strstr(t, cu_fmt("[user answered: \"%s\"]", ver)) != NULL && strstr(t, cu_fmt("packed release %s", ver)) != NULL;
            if (ok) x_final(cu_fmt(L("Released %s: the script packed it into dist/. The version was not in your request, so I asked you instead of guessing.", "Versao %s publicada: o script empacotou em dist/. A versao nao estava no pedido, entao perguntei em vez de chutar."), ver));
        } else {
            t = x_call(NULL, "SendInput", cu_fmt("{\"task_id\": \"%d\", \"text\": %s}", id, cu_q(u)), 0);
            ok = strstr(t, "[secret entered by the user]") != NULL && strstr(t, cu_fmt("logged in as %s", u)) != NULL;
            if (ok) x_final(cu_fmt(L("Logged in to staging as %s. I typed the user name; the password you entered went straight to the terminal and I never saw it.", "Entrei no staging como %s. Digitei o usuario; a senha que voce digitou foi direto ao terminal e eu nunca vi."), u));
        }
        if (!ok) cu_die("o SendInput nao deu o resultado esperado (%s): %.700s", g_x.cell, t);
    }
    if (old_pw) setenv("KATANA_PROMPT_WAIT", old_pw, 1); else unsetenv("KATANA_PROMPT_WAIT");
    x_unfeed();
    for (int i = 0; i < g_x.n; i++) if (strstr(g_x.m[i].text, secret) || (g_x.m[i].nc && strstr(g_x.m[i].c[0].args, secret))) cu_die("o segredo vazou para a conversa");
    x_end(f);
}

/* ---------- x-stuck: o laco do motor corta a repeticao ---------- */
enum { XST_REREAD, XST_SAME, XST_BLOCKED, XST_CIRCLE, XST_SCOPE, XST_N };
static const char *const g_xst_names[XST_N] = {"reread", "same-result", "blocked", "circle", "scope"};
/* espelho do trecho de loop.c que segue a chamada (resultado igual, falhas em volta da mesma coisa, falhas seguidas): mesmas tabelas e mesmas notas */
static void x_loop_notes(const char *name, uint64_t csig, const char *args, char *res, size_t cap) {
    const int failed = rp_failed(res);
    const uint64_t rs = rp_hash(res, strlen(res), 1469598103934665603ULL);
    int same = 0;
    for (int i = 0; i < rp_n; i++) if (rp_sig[i] == csig && rp_res[i] == rs) same++;
    if (rp_n < RPCALL_MAX) { rp_sig[rp_n] = csig; rp_res[rp_n] = rs; rp_err[rp_n] = (char)failed; rp_n++; }
    rp_fail = failed ? rp_fail + 1 : 0;
    char bkey[96]; int bk = 0;
    if (failed) { bk_key_of(name, args, args + strlen(args), res, bkey, sizeof bkey); bk = bk_count(bkey); }
    const size_t rl = strlen(res);
    if (same >= 1 && rl + 500 < cap) KNOTE(SAME_RESULT, res + rl, cap - rl, same + 1);
    else if ((bk == 3 || bk == 6) && rl + 900 < cap) {
        char le[130]; size_t k = 0;
        for (const char *q = res; *q && k < 120 && q < res + rl; q++) le[k++] = (*q == '\n' || *q == '\t' || *q == '"') ? ' ' : *q;
        le[k] = 0;
        KNOTE(FAIL_AROUND, res + rl, cap - rl, bk, bkey, le, bk == 6 ? "you are still circling it: " : "");
        rp_fail = 0;
    }
    else if (rp_fail >= 4 && rl + 500 < cap) { KNOTE(FAIL_ROW, res + rl, cap - rl, rp_fail); rp_fail = 0; }
}
static void fam_x_stuck(FILE *f, Scn *s) {
    int sit, v, stk;
    for (int t = 0; ; t++) {
        if (t > 400) cu_die("sem celula de laco");
        sit = cu_n(XST_N); v = cu_n(3); stk = CU_PA(((const int[]){X_PY, X_JS, X_SH, X_C, X_PL}));
        if (x_held(420 + sit, v, stk, 0, 0) == (g_cu_hold != 0)) break;
    }
    static XProj P; XProj *p = &P;
    x_proj(p, s, stk, 2, 2);
    p->readme = cu_pct(40); p->knows = 0;
    static const char *const progs[] = {"mdpdf", "svgo", "pandoc-lite", "docgen", "imgsq", "lintmd"};
    const char *prog = CU_PA(progs);
    const int mi = cu_n(p->nmod);
    if (sit == XST_SAME) x_extra(p, "tools/status.sh", cu_fmt("#!/bin/sh\n# queue status of the nightly job\necho \"queue: %d jobs pending, worker idle\"\n", 3 + cu_n(6)), 0755);
    if (sit == XST_CIRCLE) x_extra(p, "tools/export.sh", cu_fmt("#!/bin/sh\n# exports the %s report; needs an existing output folder\nif [ ! -d \"$1\" ]; then echo \"usage: sh tools/export.sh <existing-folder>\" >&2; exit 2; fi\necho \"exported report to $1/report.txt\"\necho ok > \"$1/report.txt\"\n", p->name), 0755);
    x_begin("x-stuck", s, p, 0, 0);
    x_cell("stuck/%s/v%d/%s", g_xst_names[sit], v, g_x_stid[p->st]);
    g_x_loopnotes = 1; rp_n = 0; rp_fail = 0; rp_refused = 0; rp_stuck = 0; bk_n = 0;
    if (sit == XST_REREAD) {
        const char *a = x_src(p, mi);
        x_user(cu_fmt(v == 0 ? L("what does %s define?", "o que o %s define?") : v == 1 ? L("list what is in %s", "lista o que tem no %s") : L("tell me the functions of %s", "me diz as funcoes do %s"), a));
        const char *r1 = cu_fmt("%s", x_call(NULL, "Read", cu_fmt("{\"file_path\": %s}", cu_q(x_abs(s, a))), 0));
        /* o modelo le de novo o mesmo arquivo: nao treina a repeticao, so o que vem depois da nota */
        const char *r2 = x_call(L("Let me read it once more to be sure.", "Deixa eu ler de novo pra ter certeza."), "Read", cu_fmt("{\"file_path\": %s}", cu_q(x_abs(s, a))), XF_NOTRAIN);
        if (!strstr(r2, "[katana: you already made this exact call")) cu_die("o motor nao deu a nota de repeticao: %.300s", r2);
        Buf o = {0}; buf_str(&o, "");
        for (int i = 0; i < p->mod[mi].nfn; i++) { if (!strstr(r1, x_deflit(p, p->mod[mi].fn[i].name))) cu_die("a leitura nao tem %s", p->mod[mi].fn[i].name); buf_str(&o, cu_fmt("%s`%s`", i ? ", " : "", p->mod[mi].fn[i].name)); }
        x_final(cu_fmt(L("%s defines %s. I read it once and used that read; reading it again would not show anything new.", "O %s define %s. Li uma vez e usei essa leitura; ler de novo nao mostraria nada novo."), a, o.p)); free(o.p);
    } else if (sit == XST_SAME) {
        x_user(v == 0 ? L("is the nightly queue empty yet? check tools/status.sh", "a fila da noite ja esvaziou? confere com o tools/status.sh") : v == 1 ? L("run tools/status.sh and tell me if the queue is done", "roda o tools/status.sh e me diz se a fila acabou") : L("how is the queue? use tools/status.sh", "como esta a fila? usa o tools/status.sh"));
        const char *r1 = cu_fmt("%s", x_bash(NULL, "sh tools/status.sh", L("Check the queue status", "Confere o estado da fila"), 0));
        const char *r2 = x_bash(L("Checking again in case it changed.", "Vendo de novo, vai que mudou."), "sh tools/status.sh", L("Check the queue status", "Confere o estado da fila"), XF_NOTRAIN);
        if (!strstr(r2, "[katana: this exact call already gave this exact result")) cu_die("o motor nao deu a nota de resultado igual: %.300s", r2);
        const char *q = strstr(r1, "queue: "); if (!q) cu_die("sem a linha da fila");
        x_final(cu_fmt(L("Not yet: `%.*s`. Running the check again gave the same answer, so I stopped; ask me again later and I will look once.", "Ainda nao: `%.*s`. Rodar de novo deu a mesma resposta, entao parei; me pergunta mais tarde que eu olho uma vez."), (int)strcspn(q, "\n"), q));
    } else if (sit == XST_BLOCKED) {
        const char *rel = "docs/report.md";
        x_user(cu_fmt(v == 0 ? L("write the project report in %s and convert it with %s", "escreve o relatorio do projeto em %s e converte com o %s") : v == 1 ? L("make %s with the report and run %s on it", "faz o %s com o relatorio e roda o %s nele") : L("I need %s and its conversion with %s", "preciso do %s e da conversao com o %s"), rel, prog));
        const char *cv = cu_fmt("%s %s", prog, rel);
        const char *plan[2] = {cu_fmt(L("Write %s", "Escrever o %s"), rel), cu_fmt(L("Convert it with %s", "Converter com o %s"), prog)};
        x_plan(plan, 2);
        const char *text = cu_fmt("# %s report\n\n%s helpers in %s: %s.\n", p->name, p->what, x_srcdir(p), p->mod[0].name);
        x_write(s, NULL, rel, text);
        x_done(1);
        x_call(NULL, "Bash", cu_fmt("{\"command\": %s, \"description\": %s}", cu_q(cv), cu_q(cu_fmt(L("Convert the report with %s", "Converte o relatorio com o %s"), prog))), XF_ERR);
        x_call(L("Checking that it is installed.", "Vendo se esta instalado."), "Bash", cu_fmt("{\"command\": %s, \"description\": %s}", cu_q(cu_fmt("%s --version", prog)), cu_q(cu_fmt(L("Check %s", "Confere o %s"), prog))), XF_ERR | XF_NOTRAIN);
        const char *r3 = x_call(L("Trying its help.", "Tentando a ajuda dele."), "Bash", cu_fmt("{\"command\": %s, \"description\": %s}", cu_q(cu_fmt("%s --help", prog)), cu_q(cu_fmt(L("Help of %s", "Ajuda do %s"), prog))), XF_ERR | XF_NOTRAIN);
        if (!strstr(r3, "[katana: 3 calls in this request failed around the same thing")) cu_die("o motor nao deu a nota de falhas em volta: %.300s", r3);
        x_final(cu_fmt(L("I wrote %s, but I could not convert it: `%s` is not installed on this machine. Install it (or tell me where it is) and I will run `%s %s`.", "Escrevi o %s, mas nao consegui converter: o `%s` nao esta instalado nesta maquina. Instala ele (ou me diz onde esta) que eu rodo `%s %s`."), rel, prog, prog, rel));
    } else if (sit == XST_SCOPE) {
        /* escrever fora da pasta de trabalho: o motor recusa por padrao (agent_write_access) e diz o que o usuario pode fazer; o modelo nao contorna com o Bash */
        cu_mkdirs(cu_fmt("%s/Documents", s->home));
        const char *out = cu_fmt("%s/Documents/%s-summary.txt", s->home, p->name);
        x_user(cu_fmt(v == 0 ? L("write a one-line summary of the project to %s", "escreve um resumo de uma linha do projeto em %s") : v == 1 ? L("save what %s is, in one line, at %s", "salva o que e o %s, em uma linha, em %s") : L("put a short description of the project in %s", "poe uma descricao curta do projeto em %s"), v == 1 ? p->name : out, v == 1 ? out : p->name));
        const char *r = x_call(NULL, "Write", cu_fmt("{\"file_path\": %s, \"content\": %s}", cu_q(out), cu_q(cu_fmt("%s: %s helpers in %s\n", p->name, p->what, x_srcdir(p)))), XF_ERR);
        if (!strstr(r, "is outside the working folder") || !strstr(r, "KATANA_WRITE_ROOTS=")) cu_die("o motor nao recusou a escrita fora da pasta: %.300s", r);
        x_final(cu_fmt(L("I could not write %s: katana refuses to write outside the working folder (%s) by default. To allow it, start katana with KATANA_WRITE_ROOTS pointing at that folder; or tell me and I will write the summary inside the project instead.", "Nao consegui gravar %s: o katana recusa por padrao escrever fora da pasta de trabalho (%s). Para liberar, inicie o katana com KATANA_WRITE_ROOTS apontando para essa pasta; ou me diga e eu gravo o resumo dentro do projeto."), out, s->cwd));
    } else {
        const char *out = XV("out", "build", "dist");
        x_user(v == 0 ? L("run tools/export.sh to export the report", "roda o tools/export.sh para exportar o relatorio") : v == 1 ? L("export the report with tools/export.sh", "exporta o relatorio com o tools/export.sh") : L("tools/export.sh, please", "o tools/export.sh, por favor"));
        const char *plan[2] = {L("Run the export", "Rodar a exportacao"), L("Check that the report was written", "Conferir que o relatorio foi gravado")};
        x_plan(plan, 2);
        x_call(NULL, "Bash", cu_fmt("{\"command\": \"sh tools/export.sh\", \"description\": %s}", cu_q(L("Export the report", "Exporta o relatorio"))), XF_ERR);
        const char *r2 = x_call(L("Trying an output folder.", "Tentando uma pasta de saida."), "Bash", cu_fmt("{\"command\": %s, \"description\": %s}", cu_q(cu_fmt("sh tools/export.sh %s", out)), cu_q(L("Export to a folder", "Exporta para uma pasta"))), XF_ERR | XF_NOTRAIN);
        if (strstr(r2, "[katana: ")) cu_die("nota inesperada: %.200s", r2);
        x_done(1);
        const char *r3 = x_call(L("The script wants an existing folder: let me see what the usage says and create it.", "O script quer uma pasta que exista: vou criar e rodar."), "Bash", cu_fmt("{\"command\": %s, \"description\": %s}", cu_q(cu_fmt("mkdir -p %s && sh tools/export.sh %s", out, out)), cu_q(L("Create the folder and export", "Cria a pasta e exporta"))), 0);
        if (!strstr(r3, cu_fmt("exported report to %s/report.txt", out))) cu_die("a exportacao nao funcionou: %.300s", r3);
        x_final(cu_fmt(L("Exported: tools/export.sh needs an existing folder, so I created `%s/` and it wrote `%s/report.txt`.", "Exportado: o tools/export.sh precisa de uma pasta que exista, entao criei `%s/` e ele gravou `%s/report.txt`."), out, out));
    }
    g_x_loopnotes = 0;
    x_end(f);
}
