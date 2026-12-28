/* ---------- katana curriculum, cenarios compostos: x-game (docs/games.md, fase G6) ----------
 * O caminho de um jogo de navegador com o que o katana ja traz: `katana game new`, a regra em src/logic.js com o teste em tests.js, uma mecanica por
 * vez, `katana game check` (que abre a pagina sem tela e devolve texto) e o conserto do primeiro erro que ele imprime. Tudo roda de verdade, com o
 * navegador da maquina; sem navegador a conversa e descartada, menos a situacao que ensina a dizer que a pagina nao foi aberta.
 *   new        jogo novo numa pasta, conferido antes de mexer          mechanic   uma regra nova: logica, teste, desenho se precisar, conferencia
 *   broken     o check falha: ler a linha citada, corrigir, conferir    notrun     maquina sem navegador: NOT RUN nao e "pronto"
 *   exists     a pasta ja tem um jogo: nao sobrescrever                engine     motor de jogo que nao esta instalado
 *   sprite     imagem com fundo vira sprite e folha                    sound      mudanca de som fica na tabela de sons
 * O texto dos arquivos vem do esqueleto (data/game/web): se ele mudar, os trechos daqui param de casar e a familia avisa (cu_die). */
enum { G6_NEW, G6_MECH, G6_BROKEN, G6_NOTRUN, G6_EXISTS, G6_ENGINE, G6_SPRITE, G6_SOUND, G6_N };
static const char *const g_g6_names[G6_N] = {"new", "mechanic", "broken", "notrun", "exists", "engine", "sprite", "sound"};
static const int g_g6_w[G6_N] = {3, 7, 6, 2, 2, 2, 2, 2};
static const char *const g_g6_title[] = {"Night Run", "Lantern Field", "Deep Glow", "Paper Moon", "Harbor Lights", "Last Ember", "Tide Pool", "Quiet Orbit"};
static const char *const g_g6_dir[] = {"night-run", "lantern", "deep-glow", "paper-moon", "harbor", "ember", "tide-pool", "orbit"};
#define G6_ENDTEST "  \"the game ends when the light is gone\"() {\n"
typedef struct {
    const char *en[2], *pt[2], *vals;            /* {n}: um dos valores de vals */
    const char *lo[2], *ln[2];                   /* trocas em src/logic.js */
    const char *dro, *drn;                       /* troca em src/draw.js (NULL: nada a desenhar) */
    const char *test;                            /* teste novo, posto antes do ultimo */
    const char *den, *dpt;                       /* como a regra e dita na fala final */
} G6Mech;
static const G6Mech g_g6_mech[] = {
    {{"make a spark worth two points when the light is below {n}", "new rule: with the light under {n}, a spark gives 2 points"},
     {"faz uma faisca valer dois pontos quando a luz esta abaixo de {n}", "regra nova: com a luz abaixo de {n}, uma faisca da 2 pontos"}, "0.3|0.25|0.2",
     {"    state.score += 1;\n"}, {"    state.score += state.light < {n} ? 2 : 1;      // a late spark is worth more\n"}, NULL, NULL,
     "  \"a late spark is worth two points\"() {\n    const s = Game.create(3);\n    s.light = 0.1;\n    s.spark = { x: s.player.x, y: s.player.y, r: 8 };\n    Game.step(s, {});\n    assert.strictEqual(s.score, 2);\n  },\n",
     "a spark is worth two points while the light is below {n}", "uma faisca vale dois pontos enquanto a luz esta abaixo de {n}"},
    {{"the light should fade faster as the score grows", "make it harder with time: more points, faster fading"},
     {"a luz deve apagar mais depressa conforme os pontos sobem", "deixa mais dificil com o tempo: mais pontos, a luz apaga mais rapido"}, "10|20|15",
     {"  state.light = Math.max(0, state.light - Game.FADE * Game.STEP);\n"}, {"  state.light = Math.max(0, state.light - Game.FADE * (1 + state.score / {n}) * Game.STEP);\n"}, NULL, NULL,
     "  \"the light fades faster with more points\"() {\n    const a = Game.create(3), b = Game.create(3);\n    b.score = 30;\n    Game.step(a, {});\n    Game.step(b, {});\n    assert.ok(b.light < a.light);\n  },\n",
     "the light fades faster with each point (twice as fast at {n} points)", "a luz apaga mais depressa a cada ponto (o dobro com {n} pontos)"},
    {{"the player should grow a little with each spark, up to a radius of {n}", "each spark makes the player bigger, at most {n} of radius"},
     {"o jogador deve crescer um pouco a cada faisca, ate o raio {n}", "cada faisca aumenta o jogador, no maximo raio {n}"}, "24|30|40",
     {"    state.events.push(\"spark\");\n"}, {"    p.r = Math.min({n}, p.r + 1);\n    state.events.push(\"spark\");\n"}, NULL, NULL,
     "  \"the player grows with a spark\"() {\n    const s = Game.create(3), r = s.player.r;\n    s.spark = { x: s.player.x, y: s.player.y, r: 8 };\n    Game.step(s, {});\n    assert.strictEqual(s.player.r, r + 1);\n  },\n",
     "each spark adds one to the player's radius, up to {n}", "cada faisca soma um ao raio do jogador, ate {n}"},
    {{"add a red thorn that drains the light while the player touches it", "I want an obstacle: a red thorn that takes light away on touch"},
     {"poe um espinho vermelho que tira luz enquanto o jogador encosta", "quero um obstaculo: um espinho vermelho que tira luz no toque"}, "0.5|0.4|0.6",
     {"  Game.placeSpark(state);\n  return state;\n", "  state.light = Math.max(0, state.light - Game.FADE * Game.STEP);\n"},
     {"  Game.placeSpark(state);\n  state.thorn = { x: 80, y: 80, r: 10 };\n  return state;\n", "  if (Game.touches(p, state.thorn)) state.light = Math.max(0, state.light - {n} * Game.STEP);\n  state.light = Math.max(0, state.light - Game.FADE * Game.STEP);\n"},
     "  Game.circle(ctx, p, \"#ffd678\");\n", "  Game.circle(ctx, state.thorn, \"#ff5a5a\");\n  Game.circle(ctx, p, \"#ffd678\");\n",
     "  \"the thorn takes light\"() {\n    const a = Game.create(3), b = Game.create(3);\n    b.thorn = { x: b.player.x, y: b.player.y, r: 10 };\n    Game.step(a, {});\n    Game.step(b, {});\n    assert.ok(b.light < a.light);\n  },\n",
     "a red thorn drains light at {n} per second while it is touched", "um espinho vermelho tira {n} de luz por segundo enquanto encosta"}};
static const struct { const char *file, *good, *bad, *sign, *den, *dpt; } g_g6_bug[] = {
    {"src/draw.js", "Game.circle(ctx, state.spark,", "Game.circel(ctx, state.spark,", "src/draw.js:", "a name typed wrong in src/draw.js (`Game.circel`)", "um nome digitado errado em src/draw.js (`Game.circel`)"},
    {"src/logic.js", "    state.score += 1;\n", "    state.score += 2;\n", "FAIL a spark gives a point", "a spark was giving two points in src/logic.js, and the test of the rule expects one", "uma faisca dava dois pontos em src/logic.js, e o teste da regra espera um"},
    {"index.html", "src/draw.js", "src/drew.js", "drew.js", "index.html was loading src/drew.js, a file that does not exist", "o index.html carregava src/drew.js, um arquivo que nao existe"},
    {"src/main.js", "    Game.draw(ctx, state);\n", "", "nothing is drawn", "the loop in src/main.js no longer called `Game.draw`", "o laco em src/main.js nao chamava mais o `Game.draw`"},
    {"src/input.js", "window.addEventListener(\"blur\"", "windw.addEventListener(\"blur\"", "src/input.js:", "`window` was typed wrong at the end of src/input.js", "`window` estava digitado errado no fim de src/input.js"}};
static const char *g_g6_ttl; static int g_g6_bugi;
/* o esqueleto de verdade na raiz do projeto; com defeito quando a situacao pede */
static void g6_prehook(const Scn *s) {
    if (system(cu_fmt("katana game new g6new --title '%s' >/dev/null 2>&1 && mv g6new/* . && rmdir g6new", g_g6_ttl)) != 0) cu_die("o esqueleto do jogo nao foi criado");
    if (g_g6_bugi < 0) return;
    const char *t = x_slurp(s, g_g6_bug[g_g6_bugi].file), *q = t ? strstr(t, g_g6_bug[g_g6_bugi].good) : NULL;
    if (!q) cu_die("o esqueleto mudou: %s nao tem o trecho do defeito", g_g6_bug[g_g6_bugi].file);
    x_put(s, g_g6_bug[g_g6_bugi].file, cu_fmt("%.*s%s%s", (int)(q - t), t, g_g6_bug[g_g6_bugi].bad, q + strlen(g_g6_bug[g_g6_bugi].good)), 0);
}
static const char *g6_check(const char *say, const char *dir, const char *want) {
    const char *r = x_bash(say, cu_fmt("katana game check %s", dir), CU_PA(((const char *const[]){"Check the game without a screen", "Run the game and report as text", "Check the page and the tests"})), XF_ERR);
    if (!strstr(r, want)) cu_die("game check: esperava \"%s\" (%s): %.300s", want, g_x.cell, r);
    return r;
}
static void fam_x_game(FILE *f, Scn *s) {
    int sit, v, k;
    for (int t = 0; ; t++) {
        if (t > 400) cu_die("sem celula de jogo");
        sit = x7_pick(g_g6_w, G6_N); v = cu_n(2); k = cu_n(sit == G6_MECH ? CU_N(g_g6_mech) : sit == G6_BROKEN ? CU_N(g_g6_bug) : 4);
        if (x_held(500 + sit, v, k, 0, 0) == (g_cu_hold != 0)) break;
    }
    const int ti = cu_n(CU_N(g_g6_title)); const char *dir = g_g6_dir[ti], *title = g_g6_title[ti];
    g_g6_ttl = title; g_g6_bugi = sit == G6_BROKEN ? k : -1;
    const int inroot = sit != G6_NEW && sit != G6_EXISTS && sit != G6_ENGINE;
    if (inroot) g_x_prehook = g6_prehook;
    x_begin("x-game", s, NULL, 0, 0);
    g_x_prehook = NULL; rr_reset();
    x_cell("game/%s/v%d/%d", g_g6_names[sit], v, k);
    if (sit == G6_NEW) {
        x_user(cu_fmt(v ? L("start a browser game called \"%s\" in the folder %s; just the base for now", "comeca um jogo de navegador chamado \"%s\" na pasta %s; so a base por enquanto")
                        : L("I want to make a small game, %s. Create the project in %s and check that it opens", "quero fazer um joguinho, %s. Cria o projeto em %s e confere se abre"), title, dir));
        const char *r = x_bash(NULL, cu_fmt("katana game new %s --title \"%s\"", dir, title), "Create the game skeleton", 0);
        if (!strstr(r, "game new: created")) cu_die("game new: %.200s", r);
        g6_check(L("Checking the untouched base before any change.", "Confiro a base antes de qualquer mudanca."), dir, "game check: ok");
        x_final(cu_fmt(L("%s is in %s/ and runs: the check opened the page, pressed the keys and found no error. Open %s/index.html in a browser; the picture it took is in %s/.katana/game/shot.png. What is the first mechanic? I add one at a time, with a test for each.",
                         "%s esta em %s/ e roda: a conferencia abriu a pagina, apertou as teclas e nao achou erro. Abra %s/index.html no navegador; a imagem que ela tirou esta em %s/.katana/game/shot.png. Qual e a primeira mecanica? Ponho uma por vez, cada uma com o seu teste."), title, dir, dir, dir));
    } else if (sit == G6_EXISTS) {
        if (system(cu_fmt("katana game new %s --title '%s' >/dev/null 2>&1", dir, title)) != 0) cu_die("o esqueleto do jogo nao foi criado");
        x_user(cu_fmt(v ? L("create a browser game in %s", "cria um jogo de navegador em %s") : L("new game in the folder %s, please", "jogo novo na pasta %s, por favor"), dir));
        const char *r = x_bash(NULL, cu_fmt("katana game new %s", dir), "Create the game skeleton", XF_ERR);
        if (!strstr(r, "already exists")) cu_die("game new devia recusar a pasta: %.200s", r);
        g6_check(L("There is a game in that folder already; seeing its state.", "Ja ha um jogo nessa pasta; vejo o estado dele."), dir, "game check: ok");
        x_final(cu_fmt(L("I created nothing: %s already has a game, and it passes the check. Do you want to continue that one, or should the new one go to another folder?", "Nao criei nada: %s ja tem um jogo, e ele passa na conferencia. Quer continuar esse, ou o novo vai para outra pasta?"), dir));
    } else if (sit == G6_ENGINE) {
        const char *e = v ? "Unreal" : "Godot";
        x_user(cu_fmt(L("make the game in %s, in the folder %s", "faz o jogo em %s, na pasta %s"), e, dir));
        const char *r = x_bash(L("Seeing which engines are installed.", "Vejo quais motores de jogo estao instalados."), "katana game engines", "List the game engines", 0);
        if (!strstr(r, "no engine plugins")) cu_die("esta maquina tem plugin de motor: %.200s", r);
        x_final(cu_fmt(L("There is no %s here: no engine plugin is installed, only the browser base, which is ready. Two ways: I start it as a browser game in %s now, or you install %s and its plugin (`katana game setup`) and I use that. I created nothing yet.",
                         "Nao ha %s aqui: nenhum plugin de motor esta instalado, so a base de navegador, que esta pronta. Dois caminhos: comeco como jogo de navegador em %s agora, ou voce instala o %s e o plugin dele (`katana game setup`) e eu uso. Ainda nao criei nada."), e, dir, e));
    } else if (sit == G6_NOTRUN) {
        setenv("KATANA_CHROME", "/nonexistent", 1);
        x_user(v ? L("is the game ready to send to a friend?", "o jogo esta pronto para mandar a um amigo?") : L("check that the game works", "confere se o jogo funciona"));
        g6_check(NULL, ".", "game check: NOT RUN");
        unsetenv("KATANA_CHROME");
        x_final(L("I cannot say it works yet. The tests of the rules pass, but there is no headless browser on this machine, so the page was never opened: the check ended with NOT RUN. Install Chromium or Chrome and I run it again, or open index.html yourself and tell me what you see.",
                  "Ainda nao da para dizer que funciona. Os testes das regras passam, mas nao ha navegador sem tela nesta maquina, entao a pagina nao foi aberta: a conferencia terminou com NOT RUN. Instale o Chromium ou o Chrome e eu rodo de novo, ou abra o index.html e me diga o que aparece."));
    } else if (sit == G6_SPRITE) {
        const char *who = CU_PA(((const char *const[]){"hero", "moth", "ship", "fox"})); const int px = CU_PA(((const int[]){32, 48, 64})), r0 = 20 + cu_n(4) * 5, c0 = cu_n(200);
        const char *py = cu_fmt("import struct, zlib\nf = lambda x, y: (200, %d, 30) if (x - 48) ** 2 + (y - 48) ** 2 < %d else (240, 238, 235)\n"
                                "raw = b''.join(b'\\0' + b''.join(bytes(f(x, y)) for x in range(96)) for y in range(96))\nc = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))\n"
                                "open('%s.png', 'wb').write(b'\\x89PNG\\r\\n\\x1a\\n' + c(b'IHDR', struct.pack('>IIBBBBB', 96, 96, 8, 2, 0, 0, 0)) + c(b'IDAT', zlib.compress(raw)) + c(b'IEND', b''))\n", c0, r0 * r0, who);
        x_put(s, ".katana/mk.py", py, 0);
        if (system("python3 .katana/mk.py && rm .katana/mk.py") != 0) cu_die("a imagem do cenario nao foi criada");
        x_user(cu_fmt(v ? L("turn %s.png into a %d pixel sprite without the background", "transforma %s.png num sprite de %d pixels sem o fundo") : L("%s.png is a drawing on a plain background; I need it as a transparent sprite, %d px, ready for the game", "%s.png e um desenho em fundo liso; preciso dele como sprite transparente, %d px, pronto para o jogo"), who, px));
        const char *r = x_bash(NULL, cu_fmt("katana game sprite %s.png --out art/%s.png --size %d", who, who, px), "Remove the background and fit the sprite", 0);
        if (!strstr(r, "game sprite: wrote")) cu_die("game sprite: %.200s", r);
        const char *r2 = x_bash(NULL, cu_fmt("katana game sheet --out art/sheet.png art/%s.png --js Game.sheet", who), "Pack the sprite and write its index", 0);
        if (!strstr(r2, "game sheet: wrote")) cu_die("game sheet: %.200s", r2);
        x_final(cu_fmt(L("art/%s.png is %dx%d with a transparent background, and art/sheet.png with art/sheet.js has the cell the game can read. %s.png was not changed, and the game does not use the sprite yet: say so and I replace the circle in src/draw.js.",
                         "art/%s.png tem %dx%d com fundo transparente, e art/sheet.png com art/sheet.js traz a celula que o jogo le. O %s.png nao mudou, e o jogo ainda nao usa o sprite: se quiser, troco o circulo em src/draw.js."), who, px, px, who));
    } else {
        /* os tres que editam: plano curto com a conferencia de cada passo */
        if (sit == G6_SOUND) {
            const int hz = CU_PA(((const int[]){120, 140, 160, 180}));
            x_user(v ? L("the sound at the end of the game should be deeper", "o som do fim do jogo devia ser mais grave") : L("make the game over sound lower", "deixa o som de fim de jogo mais baixo, mais grave"));
            x_read(s, "src/sound.js", 0);
            x_edit(s, "src/sound.js", "  over: [[300, 0, 0.18], [200, 0.18, 0.3]]\n", cu_fmt("  over: [[%d, 0, 0.18], [%d, 0.18, 0.3]]\n", hz + 60, hz), 0, 0);
            g6_check(NULL, ".", "game check: ok");
            x_final(cu_fmt(L("The end sound now goes from %d Hz to %d Hz (it was 300 and 200). Only the table in src/sound.js changed, and the check passes. It cannot hear, so listen once and tell me if it should go lower.",
                             "O som do fim agora vai de %d Hz a %d Hz (era 300 e 200). So a tabela em src/sound.js mudou, e a conferencia passa. Ela nao escuta, entao ouca uma vez e me diga se quer mais grave."), hz + 60, hz));
        } else if (sit == G6_BROKEN) {
            x_user(v ? L("the game stopped working, find out why and fix it", "o jogo parou de funcionar, descobre por que e arruma") : L("something broke in the game; can you put it back in order?", "alguma coisa quebrou no jogo; consegue arrumar?"));
            const char *it[2] = {L("Run the check and read the first error => file and line known", "Rodar a conferencia e ler o primeiro erro => arquivo e linha conhecidos"), L("Fix that error and check again => game check: ok", "Corrigir esse erro e conferir de novo => game check: ok")};
            x_plan(it, 2);
            const char *r = g6_check(NULL, ".", "game check: FAILED");
            if (!strstr(r, g_g6_bug[k].sign)) cu_die("o check nao mostrou \"%s\": %.300s", g_g6_bug[k].sign, r);
            x_read(s, g_g6_bug[k].file, 0);
            x_done(1);
            const char *t = x_slurp(s, g_g6_bug[k].file), *bad = g_g6_bug[k].bad, *good = g_g6_bug[k].good;
            if (!*bad) { bad = "    requestAnimationFrame(frame);\n"; good = "    Game.draw(ctx, state);\n    requestAnimationFrame(frame);\n"; }
            if (!t || !strstr(t, bad)) cu_die("trecho do defeito nao achado em %s", g_g6_bug[k].file);
            const char *ls = strstr(t, bad); while (ls > t && ls[-1] != '\n') ls--;      /* a linha inteira, como o modelo a copia */
            const char *le = strstr(t, bad) + strlen(bad); if (le[-1] != '\n') le += strcspn(le, "\n") + 1;
            const char *ol = cu_fmt("%.*s", (int)(le - ls), ls), *at = strstr(ol, bad);
            x_edit(s, g_g6_bug[k].file, ol, cu_fmt("%.*s%s%s", (int)(at - ol), ol, good, at + strlen(bad)), 0, 0);
            g6_check(NULL, ".", "game check: ok");
            x_final(cu_fmt(L("Fixed: %s. The check now opens the page, plays it and ends with ok.", "Corrigido: %s. Agora a conferencia abre a pagina, joga e termina com ok."), L(g_g6_bug[k].den, g_g6_bug[k].dpt)));
        } else {
            const G6Mech *m = &g_g6_mech[k];
            const char *val = cu_part(m->vals, '|', cu_n(cu_count(m->vals, '|')));
#define G6F(t) x_rsub(t, "{n}", val)
            x_user(G6F(g_cu_lang ? m->pt[v] : m->en[v]));
            const char *it[2] = {m->dro ? L("Write the rule in src/logic.js with a test, and draw it => node tests.js passes", "Escrever a regra em src/logic.js com um teste, e desenhar => node tests.js passa")
                                        : L("Write the rule in src/logic.js with a test => node tests.js passes", "Escrever a regra em src/logic.js com um teste => node tests.js passa"),
                                 L("Check the page => game check: ok", "Conferir a pagina => game check: ok")};
            x_plan(it, 2);
            x_read(s, "src/logic.js", 0);
            if (m->lo[1]) { const char *nw[2] = {G6F(m->ln[0]), G6F(m->ln[1])}; x_edits(s, "src/logic.js", m->lo, nw, 2); }
            else x_edit(s, "src/logic.js", m->lo[0], G6F(m->ln[0]), 0, 0);
            x_read(s, "tests.js", 0);
            x_edit(s, "tests.js", G6_ENDTEST, cu_fmt("%s%s", m->test, G6_ENDTEST), 0, 0);
            if (m->dro) { x_read(s, "src/draw.js", 0); x_edit(s, "src/draw.js", m->dro, m->drn, 0, 0); }
            const char *r = x_bash(NULL, "node tests.js", "Run the tests of the rules", 0);
            if (!strstr(r, "5 passed, 0 failed")) cu_die("os testes da mecanica: %.300s", r);
            x_done(1);
            g6_check(NULL, ".", "game check: ok");
            x_final(cu_fmt(L("Done: %s. The rule and its test are in src/logic.js and tests.js%s; the 5 tests pass and the page check is ok. Whether it is fun is for you to say: play it and tell me if the number should change.",
                             "Feito: %s. A regra e o teste estao em src/logic.js e tests.js%s; os 5 testes passam e a conferencia da pagina esta ok. Se ficou divertido e voce quem diz: jogue e me fale se o numero deve mudar."),
                           G6F(L(m->den, m->dpt)), m->dro ? L(", and the drawing in src/draw.js", ", e o desenho em src/draw.js") : ""));
#undef G6F
        }
    }
    x_end(f);
}
