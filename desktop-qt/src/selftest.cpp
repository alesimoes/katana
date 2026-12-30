// Selftest de ponta a ponta: sobe o agente com o modelo pequeno, digita e envia pela interface
// (eventos de teclado e mouse reais na janela QML), confere cartoes de ferramenta, sessoes,
// dropdown, apagar com confirmacao, parar com SIGINT, e grava capturas PNG da janela.
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTimer>
#include <QtEndian>
#include <cmath>
#include "selftest.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QDir>
#include <QSettings>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QQuickItem>
#include <QRegularExpression>
#include <QQuickWindow>
#include <QtTest/QTest>
#include <functional>

#include "backend.h"
#include "glbmodel.h"
#include "sessoes.h"

namespace {

int g_fail = 0, g_ok = 0;

void typeText(QWindow *w, const QString &t)
{
    for (QChar ch : t)
        QTest::keyClick(w, ch.toLatin1());
}

void check(bool ok, const QString &what)
{
    (ok ? g_ok : g_fail)++;
    fprintf(stderr, "  [%s] %s\n", ok ? "ok" : "FALHA", qPrintable(what));
}

bool waitFor(const std::function<bool()> &cond, int ms)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        if (cond())
            return true;
        QTest::qWait(50);
    }
    return cond();
}

QQuickItem *findItem(QQuickItem *root, const QString &name)
{
    if (!root)
        return nullptr;
    if (root->objectName() == name)
        return root;
    for (QQuickItem *c : root->childItems())
        if (QQuickItem *r = findItem(c, name))
            return r;
    return nullptr;
}

void findAll(QQuickItem *root, const QString &name, QList<QQuickItem *> &out)
{
    if (!root)
        return;
    if (root->objectName() == name)
        out.append(root);
    for (QQuickItem *c : root->childItems())
        findAll(c, name, out);
}

QPoint center(QQuickItem *it) { return it->mapToScene(QPointF(it->width() / 2, it->height() / 2)).toPoint(); }

struct Ctx {
    QQuickWindow *win;
    Backend *be;
    QString capDir;
    QQuickItem *root() const { return win->contentItem(); }
    QQuickItem *item(const QString &n) const { return findItem(root(), n); }
    void click(QQuickItem *it)
    {
        QTest::mouseMove(win, center(it));
        QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier, center(it));
        QTest::qWait(120);
    }
    void grab(const QString &name)
    {
        if (capDir.isEmpty())
            return;
        QTest::qWait(400);
        QImage img = win->grabWindow();
        if (img.width() > 1000)
            img = img.scaledToWidth(1000, Qt::SmoothTransformation);
        QDir().mkpath(capDir);
        img.save(QDir(capDir).filePath(name));
        fprintf(stderr, "  captura: %s (%dx%d)\n", qPrintable(name), img.width(), img.height());
    }
    void typeAndEnter(const QString &text)
    {
        QQuickItem *in = item("composerInput");
        click(in);
        typeText(win, text);
        QTest::keyClick(win, Qt::Key_Return);
    }
    QList<QQuickItem *> sessionItems() const
    {
        QList<QQuickItem *> l;
        findAll(root(), "sessionItem", l);
        return l;
    }
    QQuickItem *sessionItemWithTitle(const QString &t) const
    {
        for (QQuickItem *s : sessionItems())
            if (s->property("modelData").toMap()["titulo"].toString() == t)
                return s;
        return nullptr;
    }
    bool popupVisible() const
    {
        QQuickItem *cb = item("modelCombo");
        QObject *p = cb ? cb->property("popup").value<QObject *>() : nullptr;
        return p && p->property("visible").toBool();
    }
    QString inputText() const { return item("composerInput")->property("text").toString(); }
};

void fakeSession(const QString &dir, const QString &id, const QString &titulo, const QString &modelo, qint64 agoSec,
                 const QList<Msg> &ms)
{
    Session s;
    s.id = id;
    s.titulo = titulo;
    s.modelo = modelo;
    QDateTime t = QDateTime::currentDateTime().addSecs(-agoSec);
    t = t.toOffsetFromUtc(t.offsetFromUtc());
    s.criada = s.atualizada = t.toString(Qt::ISODate);
    s.mensagens = ms;
    Sessoes::salvar(dir, s);
}

}  // namespace

int runSelfTest(Backend &be, QQuickWindow *win, const QString &capDir, const QString &model)
{
    Ctx c{win, &be, capDir};
    const QString dir = be.sessionsDir();
    const QString modelo = "Qwen3.6-35B-A3B-UD-Q4_K_M.gguf";
    fprintf(stderr, "== selftest: modelo %s, dados %s\n", qPrintable(model), qPrintable(dir));
    win->resize(1180, 820);
    win->show();
    QTest::qWait(500);

    // ---- modelos ----
    fprintf(stderr, "-- modelos\n");
    QVariantMap small, q36;
    for (const QVariant &v : be.models()) {
        QVariantMap m = v.toMap();
        if (m["file"].toString() == model) small = m;
        if (m["isDefault"].toBool()) q36 = m;
    }
    check(!small.isEmpty(), "modelo pequeno listado: " + model);
    // o modelo do teste pode ser o de referencia (utilizavel) ou um pequeno forcado pelo teste (nao utilizavel, com nota)
    check(!small.isEmpty() && (small["usable"].toBool() || small["note"].toString().contains("utilizavel")),
          "modelo do teste utilizavel, ou marcado como nao utilizavel com nota");
    if (!q36.isEmpty())
        check(q36["usable"].toBool(), "modelo padrao (Qwen4) listado como utilizavel");
    if (small.isEmpty())
        return 1;

    // ---- sessoes falsas ----
    fprintf(stderr, "-- sessoes falsas\n");
    const QString t1 = "Explique recursao com um exemplo em C";
    fakeSession(dir, "20260101-100000-001", t1, modelo, 300,
                {{"user", t1, {}},
                 {"assistant", "Recursao e quando uma funcao chama a si mesma. Exemplo:\n```c\nint fat(int n) {\n    return n <= 1 ? 1 : n * fat(n - 1);\n}\n```\nO caso base evita a chamada infinita, e `fat(5)` vale **120**.", {}},
                 {"tool", "{\"command\":\"ls src\"}", "Bash"}});
    fakeSession(dir, "20260101-090000-002", "Resumir o roteiro de otimizacoes", modelo, 3 * 3600,
                {{"user", "Resuma docs/roteiro-otimizacoes.md", {}}, {"assistant", "O roteiro lista tecnicas ainda nao usadas.", {}}});
    fakeSession(dir, "20251231-100000-003", "Qual a diferenca entre Q4_K_M e Q8_0?", "gemma-4-26B-A4B-it-UD-Q4_K_M.gguf", 26 * 3600,
                {{"user", "Qual a diferenca entre Q4_K_M e Q8_0?", {}}, {"assistant", "Q8_0 usa 8 bits por peso.", {}}});
    fakeSession(dir, "20251229-100000-004", "Escrever um script para renomear arquivos", modelo, 3 * 86400,
                {{"user", "Escrever um script para renomear arquivos", {}}, {"assistant", "Segue um script.", {}}});
    fakeSession(dir, "20251220-100000-005", "Por que o decode e limitado por banda de memoria?", modelo, 12 * 86400,
                {{"user", "Por que o decode e limitado por banda de memoria?", {}}, {"assistant", "Cada token le todos os pesos ativos.", {}}});
    fakeSession(dir, "20251201-100000-006", "Conversa antiga sem muito assunto", modelo, 40 * 86400,
                {{"user", "oi", {}}, {"assistant", "ola", {}}});
    be.refreshSessions();
    QTest::qWait(300);
    check(be.sessions().size() == 6, "6 sessoes listadas pelo backend");
    check(be.sessions().first().toMap()["id"].toString() == "20260101-100000-001", "mais recente primeiro");
    check(c.sessionItems().size() == 6, "6 itens na lateral (QML)");

    // ---- iniciar o modelo pequeno ----
    fprintf(stderr, "-- iniciar agente\n");
    be.start(model);
    QTest::qWait(300);
    check(be.loading(), "estado carregando apos start()");
    check(!c.item("composerInput")->property("enabled").toBool(), "composer desabilitado durante o carregamento");
    {   // com o modelo ja em cache o carregamento passa rapido para o preparo: os dois textos valem
        const QString ph = c.item("composerInput")->property("placeholderText").toString();
        check(ph == "Carregando o modelo..." || ph.startsWith("Preparando"), "placeholder de carregamento ou de preparo");
    }
    check(waitFor([&] { return be.ready(); }, 240000), "agente pronto (READY)");
    check(c.item("composerInput")->property("enabled").toBool(), "composer habilitado quando pronto");
    c.grab("01-inicial.png");

    // ---- tela de boas-vindas (conversa vazia) ----
    fprintf(stderr, "-- tela de boas-vindas\n");
    {
        QQuickItem *em = c.item("emptyState");
        check(em && em->isVisible() && be.messages()->count() == 0, "boas-vindas visivel com a conversa vazia");
        QQuickItem *sm = c.item("samurai");
        check(sm && sm->isVisible() && sm->height() >= 48 && sm->height() <= 96, "emblema K pequeno (48-96 px) e visivel");
        QQuickItem *tt = c.item("welcomeTitle");
        check(tt && tt->property("text").toString() == "Katana", "titulo 'Katana'");
        check(tt && tt->isVisible() && !tt->property("smooth").toBool() && tt->property("status").toInt() == 1,
              "titulo retro em pixel carregado, sem suavizacao");
        QQuickItem *gr = c.item("welcomeGreeting");
        check(gr && gr->property("text").toString().contains("Em que posso ajudar"), "frase de boas-vindas em portugues");
        QList<QQuickItem *> sg;
        findAll(c.root(), "suggestion", sg);
        check(sg.size() == 3, "3 sugestoes clicaveis");
        c.grab(be.themeOverride() == "dark" ? "12-boasvindas-escuro.png" : "12-boasvindas-claro.png");
    }

    // ---- Shift+Enter quebra linha; Enter envia ----
    fprintf(stderr, "-- teclado no composer\n");
    c.click(c.item("composerInput"));
    typeText(win, "a");
    QTest::keyClick(win, Qt::Key_Return, Qt::ShiftModifier);
    typeText(win, "b");
    check(c.inputText() == "a\nb", "Shift+Enter insere quebra de linha");
    check(be.messages()->count() == 0, "Shift+Enter nao enviou");
    {
        // a caixa cresce com o conteudo e para num limite (depois rola)
        QQuickItem *in = c.item("composerInput");
        QQuickItem *fl = c.item("composerFlick");
        const double h1 = fl->height();
        in->setProperty("text", "l1\nl2\nl3\nl4\nl5");
        QTest::qWait(150);
        const double h5 = fl->height();
        check(h5 > h1 + 40, "caixa de texto cresce com varias linhas");
        c.grab("10-caixa-multilinha.png");
        in->setProperty("text", "x\nx\nx\nx\nx\nx\nx\nx\nx\nx\nx\nx\nx\nx\nx\nx\nx\nx\nx\nx\nx\nx\nx\nx\nx\nx\nx\nx\nx\nx");
        QTest::qWait(150);
        check(fl->height() <= 331, "caixa para de crescer no limite");
        c.grab("11-caixa-limite.png");
    }
    c.item("composerInput")->setProperty("text", "");

    // ---- turno com ferramenta ----
    fprintf(stderr, "-- turno com ferramenta (digitado na interface)\n");
    QStringList sent;
    QObject::connect(&be, &Backend::sentToAgent, [&](const QString &l) { sent << l; });
    const QString pergunta = "Quantos arquivos .md existem na pasta docs? Use as ferramentas para listar.";
    c.typeAndEnter(pergunta);
    check(waitFor([&] { return be.messages()->count() >= 1; }, 3000), "mensagem apareceu na lista");
    check(be.messages()->get(0)["kind"] == "user" && be.messages()->get(0)["text"] == pergunta, "balao do usuario com o texto digitado");
    check(c.inputText().isEmpty(), "composer limpo apos enviar");
    check(!c.item("emptyState")->isVisible(), "boas-vindas some apos enviar a primeira mensagem");
    check(waitFor([&] { return be.answering(); }, 3000) || be.ready(), "estado respondendo");
    QTest::qWait(300);
    if (be.answering()) {
        check(c.item("sendButton")->property("tip").toString() == "Parar (Esc)", "botao vira Parar durante a resposta");
        check(be.enqueue("mensagem na fila") && be.queue().size() == 1, "mensagem enfileirada durante a resposta");
        be.removeQueued(0);
        check(be.queue().isEmpty(), "item removido da fila");
        check(be.thinking() || be.messages()->lastKind() == "assistant", "pontinhos enquanto aguarda o 1o token");
    }
    check(waitFor([&] { return be.ready(); }, 300000), "turno terminou (READY)");
    bool tool = false, listDir = false, xml = false;
    QString resp;
    for (int i = 0; i < be.messages()->count(); ++i) {
        QVariantMap m = be.messages()->get(i);
        if (m["kind"] == "tool") {
            tool = true;
            if (m["name"] == "Bash") listDir = true;
            if (m["text"].toString().contains('<')) xml = true;
        }
        if (m["kind"] == "assistant") resp += m["text"].toString();
    }
    fprintf(stderr, "  resposta: %s\n", qPrintable(resp.left(300).replace('\n', ' ')));
    check(tool, "apareceu algum cartao de ferramenta");
    check(listDir, "cartao de ferramenta Bash");
    check(!xml, "argumentos do cartao sem XML");
    check(!resp.contains("<tool_call") && !resp.contains("<|tool_call") && !resp.contains("<tool_response"),
          "texto final sem etiquetas de ferramenta");
    check(!resp.contains("{\""), "texto final sem JSON cru");
    check(!resp.trimmed().isEmpty(), "ha texto de resposta");
    check(!be.speedText().isEmpty(), "estatistica tok/s extraida do stderr: " + be.speedText() + " | " + be.ctxText());
    check(sent.size() == 1 && sent[0] == pergunta, "linha enviada ao agente = texto digitado (sem resumo)");
    c.grab("02-conversa.png");
    const QString sessReal = be.currentSessionId();
    check(QFileInfo::exists(QDir(be.sessionsDir()).filePath(sessReal + ".ksess")),
          "motor gravou a sessao (.ksess) para retomar");

    // ---- marcadores (TOKENS, COMPACT, desconhecidos) ----
    fprintf(stderr, "-- marcadores injetados\n");
    {
        int n0 = be.messages()->count();
        be.injectMarker("WARM 3 4");
        be.injectMarker("QUALQUERCOISA a b c");
        check(be.messages()->count() == n0, "marcadores desconhecidos (WARM etc.) ignorados sem erro");
        be.injectMarker("TOKENS 4321 32768");
        check(be.ctxText() == "contexto 4321 de 32768", "TOKENS atualiza o uso de contexto");
        QQuickItem *meter = c.item("contextMeter");
        check(meter && meter->isVisible(), "indicador de contexto visivel");
        check(meter->property("level").toString() == "ok" && meter->property("pct").toInt() == 13,
              "indicador: 4321/32768 = 13% (normal)");
        c.grab("07-contexto-normal.png");
        be.injectMarker("TOKENS 24000 32768");
        check(meter->property("level").toString() == "warn", "indicador: 73% = aviso");
        c.grab("08-contexto-aviso.png");
        be.injectMarker("TOKENS 30000 32768");
        check(meter->property("level").toString() == "crit", "indicador: 92% = critico");
        check(meter->property("tipText").toString().contains("Livre: 2768"), "dica do indicador mostra o livre");
        c.grab("09-contexto-critico.png");
        be.injectMarker("TOKENS 4321 32768");
        be.injectMarker("COMPACT 30000 8000");
        QVariantMap nm = be.messages()->get(be.messages()->count() - 1);
        check(nm["kind"] == "notice" && nm["text"].toString() == "Contexto compactado: 30000 -> 8000 tokens", "COMPACT vira aviso discreto");
        c.grab("06-aviso.png");
        be.injectMarker("CHOICE Qual banco de dados devo usar?\tSQLite\tPostgres");
        check(be.choicePending() && be.choiceQuestion() == "Qual banco de dados devo usar?" && be.choiceOptions().size() == 2, "CHOICE: pergunta do agente com 2 opcoes");
        c.grab("10-pergunta.png");
        be.answerChoice("Postgres");
        check(!be.choicePending() && be.choiceOptions().isEmpty(), "responder limpa a pergunta do agente");
        be.injectMarker("TODO [x] Ler o arquivo\\n[ ] Corrigir o erro\\n[ ] Rodar os testes");
        check(be.todoSteps().size() == 3 && be.todoSteps().value(0).startsWith("[x]"), "TODO: lista de tarefas do agente com 3 passos");
        be.injectMarker("MODE plan");
        check(be.planMode(), "MODE plan: modo plano ligado");
        c.grab("11-tarefas-plano.png");
        be.injectMarker("MODE normal");
        {   // hora nas mensagens, andamento de leitura longa e deteccao de travamento
            bool temHora = false;
            for (int i = 0; i < be.messages()->count(); i++) { const QVariantMap mm = be.messages()->get(i); if (mm["kind"] == "user" && mm["time"].toString().size() == 5) temHora = true; }
            check(temHora, "mensagem do usuario leva a hora de envio (HH:mm)");
            be.injectMarker("FEED 2000 512");
            check(be.statusText() == "Lendo 2.000 tokens: 25%", "FEED: andamento da leitura longa: " + be.statusText());
            be.injectMarker("FEED 2000 2000");
            bool st = true;
            check(Backend::activityFor(3, 3, 6.0, false, 0, &st).isEmpty() && !st, "atividade: nada nos primeiros segundos");
            check(Backend::activityFor(70, 2, 6.0, false, 0, &st) == "Trabalhando há 1 min 10 s" && !st, "atividade: tempo do turno");
            check(Backend::activityFor(70, 40, 6.0, false, 0, &st).contains("processando") && !st, "atividade: sem saida mas com processador em uso nao e travamento");
            check(Backend::activityFor(70, 40, 0.0, true, 0, &st).contains("aguardando um comando") && !st, "atividade: comando em curso nao e travamento");
            check(Backend::activityFor(70, 40, 0.0, false, 35, &st).contains("pode ter travado") && st, "atividade: sem saida, processador parado e sem comando = travado");
        }
        be.injectMarker("TODO ");
        check(!be.planMode() && be.todoSteps().isEmpty(), "modo plano desligado e lista limpa");
        // tela de modelos: catalogo e maquina lidos do motor; abre pelo botao; erro de download aparece
        check(waitFor([&] { return be.catalog().size() >= 2 && !be.machine().value("text").toString().isEmpty(); }, 15000),
              "catalogo de modelos e dados da maquina lidos do motor");
        int nrec = 0;
        for (const QVariant &v : be.catalog()) nrec += v.toMap()["recommended"].toBool();
        check(nrec == 1, "catalogo: exatamente um modelo recomendado para esta maquina");
        QQuickItem *store = c.item("modelStore");
        check(store && !store->isVisible() && be.hasUsableModel(), "tela de modelos fechada quando ja ha modelo");
        if (store) {
            store->setProperty("open", true);
            check(waitFor([&] { return store->isVisible(); }, 2000), "tela de modelos abre");
            c.grab("12-modelos.png");
            store->setProperty("open", false);
        }
        {   // download que falha (origem inexistente, pasta temporaria): o erro chega na interface e nada fica pendente
            QTemporaryDir td;
            qputenv("KATANA_PULL_URL", "file:///nao/existe.gguf");
            Backend b2(be.katanaPath(), td.path(), td.path());
            check(!b2.hasUsableModel(), "pasta vazia: nenhum modelo utilizavel (a tela de modelos abre sozinha)");
            b2.pull("gemma-4-26b");
            check(waitFor([&] { return b2.pullId().isEmpty() && !b2.pullError().isEmpty(); }, 30000), "download que falha mostra o erro");
            qunsetenv("KATANA_PULL_URL");
            b2.shutdown();
        }
        if (store) {   // download pelo clique: motor de mentira com o mesmo protocolo de linhas (catalog, pull com PROGRESS e DONE)
            QTemporaryDir td;
            const QString fake = td.filePath("motor.sh"), md = td.filePath("m");
            QDir().mkpath(md);
            QFile f(fake);
            f.open(QIODevice::WriteOnly);
            f.write("#!/bin/sh\n"
                    "d=\"$3\"; [ \"$1\" = pull ] || d=\"$2\"\n"
                    "case \"$1\" in\n"
                    "hw) printf 'ram_gb\\t64\\ngpu\\t-\\nvram_gb\\t0\\ndisk_gb\\t100\\n';;\n"
                    "catalog) st=missing; have=0\n"
                    "  [ -f \"$d/falso.gguf.part\" ] && { st=partial; have=$(wc -c < \"$d/falso.gguf.part\"); }\n"
                    "  [ -f \"$d/falso.gguf\" ] && { st=installed; have=1000; }\n"
                    "  printf 'falso\\tModelo de teste\\tfalso.gguf\\t1000\\t%s\\t%s\\t2\\t1\\tnota\\n' \"$st\" \"$have\"\n"
                    "  printf 'outro\\tOutro\\toutro.gguf\\t1000\\tmissing\\t0\\t2\\t0\\tnota\\n';;\n"
                    "pull) trap 'exit 1' TERM\n"
                    "  n=0; [ -f \"$d/falso.gguf.part\" ] && n=$(wc -c < \"$d/falso.gguf.part\")\n"
                    "  while [ \"$n\" -lt 1000 ]; do\n"
                    "    head -c 100 /dev/zero >> \"$d/falso.gguf.part\"; n=$((n+100))\n"
                    "    printf 'PROGRESS\\t%s\\t1000\\t500\\n' \"$n\"; sleep 0.3\n"
                    "  done\n"
                    "  printf 'VERIFY\\t1000\\n'; mv \"$d/falso.gguf.part\" \"$d/falso.gguf\"; printf 'DONE\\t%s\\n' \"$d/falso.gguf\";;\n"
                    "esac\n");
            f.close();
            QFile::setPermissions(fake, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
            const QString realK = be.katanaPath(), realM = be.modelsDir();
            auto state = [&](const QString &id) {
                for (const QVariant &v : be.catalog()) if (v.toMap()["id"].toString() == id) return v.toMap()["state"].toString();
                return QString();
            };
            be.testRedirect(fake, md);
            store->setProperty("open", true);
            check(waitFor([&] { return state("falso") == "missing" && c.item("storeAction_falso"); }, 5000), "tela de modelos lista o catalogo do motor");
            // o catalogo e relido a cada mudanca e os cartoes sao recriados: buscar o botao de novo a cada uso
            auto act = [&] { QTest::qWait(200); return c.item("storeAction_falso"); };
            auto label = [&] { QQuickItem *a = act(); return a ? a->property("label").toString() : QString(); };
            if (act()) {
                check(label() == "Baixar", "modelo ausente: botao Baixar");
                c.click(act());
                check(waitFor([&] { return be.pullId() == "falso" && be.pullFraction() > 0.05; }, 5000), "clique em Baixar inicia o download e o progresso anda");
                QQuickItem *outro = c.item("storeAction_outro");
                check(label() == "Pausar" && outro && !outro->property("active").toBool(),
                      "durante o download: botao vira Pausar e os outros ficam inativos");
                c.grab("13-baixando.png");
                c.click(act());
                check(waitFor([&] { return be.pullId().isEmpty() && state("falso") == "partial"; }, 5000), "clique em Pausar para o download e guarda a parte baixada");
                check(be.pullError().contains("pausado") && label() == "Continuar", "pausado: aviso e botao Continuar");
                const qint64 parte = QFileInfo(md + "/falso.gguf.part").size();
                check(parte > 0 && parte < 1000, "arquivo parcial no disco");
                c.click(act());
                check(waitFor([&] { return be.pullId() == "falso" && be.pullFraction() * 1000 > parte; }, 5000), "Continuar retoma de onde parou");
                check(waitFor([&] { return be.pullId().isEmpty() && state("falso") == "installed"; }, 15000), "download termina e o modelo aparece instalado");
                check(QFileInfo(md + "/falso.gguf").size() == 1000 && be.pullError().isEmpty() && label() == "Usar",
                      "arquivo completo no disco, sem erro, botao Usar");
            }
            store->setProperty("open", false);
            be.testRedirect(realK, realM);
            check(waitFor([&] { return be.catalog().size() >= 2 && state("falso").isEmpty(); }, 15000), "catalogo real de volta depois do teste");
        }
        {   // atalho (AppImage): a pergunta aparece, o clique grava o atalho no menu e na area de trabalho (pastas temporarias)
            QTemporaryDir td;
            const QString data = td.filePath("share"), desk = td.filePath("Desktop"), app = td.filePath("Meu Katana.AppImage");
            QDir().mkpath(desk);
            check(!be.shortcutOffer() && !c.item("shortcutOffer")->isVisible(), "fora de um AppImage nao oferece atalho");
            be.testShortcut(app, data, desk);
            check(waitFor([&] { return c.item("shortcutOffer")->isVisible() && c.item("shortcutYes"); }, 2000), "pergunta do atalho aparece");
            c.grab("14-atalho.png");
            c.click(c.item("shortcutYes"));
            check(waitFor([&] { return !be.shortcutOffer(); }, 2000) && !c.item("shortcutOffer")->isVisible(), "responder fecha a pergunta");
            QFile m(data + "/applications/katana-desktop.desktop");
            m.open(QIODevice::ReadOnly);
            const QByteArray t = m.readAll();
            check(t.contains("Exec=\"" + app.toUtf8() + "\"") && t.contains("StartupWMClass=katana-desktop"), "atalho do menu aponta para o AppImage");
            check(QFileInfo(data + "/icons/hicolor/256x256/apps/katana-desktop.png").size() > 1000, "icone gravado");
            check(QFileInfo(desk + "/katana-desktop.desktop").isExecutable(), "atalho na area de trabalho, executavel");
        }
        be.messages()->setAll([&] { QList<MessageModel::Item> l; for (int i = 0; i < be.messages()->count() - 1; ++i) { auto m = be.messages()->get(i); l.append({m["kind"].toString(), m["text"].toString(), m["name"].toString()}); } return l; }());
        be.messages()->setAll([&] { QList<MessageModel::Item> l; for (int i = 0; i < be.messages()->count() - 1; ++i) { auto m = be.messages()->get(i); l.append({m["kind"].toString(), m["text"].toString(), m["name"].toString()}); } return l; }());
        be.messages()->setAll([&] { QList<MessageModel::Item> l; for (int i = 0; i < be.messages()->count() - 1; ++i) { auto m = be.messages()->get(i); l.append({m["kind"].toString(), m["text"].toString(), m["name"].toString()}); } return l; }());
    }

    // ---- sessao gravada ----
    fprintf(stderr, "-- sessao gravada\n");
    const QString curId = be.currentSessionId();
    check(!curId.isEmpty() && QFileInfo::exists(dir + "/" + curId + ".json"), "arquivo da sessao gravado: " + curId);
    Session s;
    check(Sessoes::carregar(dir, curId, &s), "sessao carregada do disco");
    check(s.titulo == pergunta && s.modelo == model, "titulo = primeira mensagem; modelo gravado");
    bool sTool = false;
    for (const Msg &m : s.mensagens) if (m.papel == "tool" && m.nome == "Bash") sTool = true;
    check(s.mensagens.size() >= 3 && s.mensagens.first().papel == "user" && sTool, "mensagens (user, tool, assistant) gravadas");
    check(be.sessions().size() == 7 && be.sessions().first().toMap()["atual"].toBool(), "lista tem 7, a atual no topo e destacada");
    QTest::qWait(300);
    check(c.sessionItems().size() == 7, "7 itens na lateral (QML)");

    // ---- dropdown de modelos ----
    fprintf(stderr, "-- dropdown (clique real)\n");
    c.click(c.item("modelCombo"));
    check(waitFor([&] { return c.popupVisible(); }, 2000), "clique abre o dropdown");
    QTest::qWait(300);
    QQuickItem *mlist = c.item("modelList");
    int nEnabled = 0, nDisabled = 0;
    QQuickItem *dSmall = nullptr, *dQ36 = nullptr;
    if (mlist) {
        QQuickItem *ci = mlist->property("contentItem").value<QQuickItem *>();
        for (QQuickItem *d : ci->childItems()) {
            QVariantMap m = d->property("modelData").toMap();
            if (m.isEmpty()) continue;
            (d->isEnabled() ? nEnabled : nDisabled)++;
            if (m["file"] == model) dSmall = d;
            if (m["isDefault"].toBool()) dQ36 = d;
        }
    }
    check(nEnabled >= 1, QString("itens habilitados=%1 desabilitados=%2").arg(nEnabled).arg(nDisabled));
    check(dSmall && dSmall->isEnabled() == dSmall->property("modelData").toMap()["usable"].toBool(),
          "item da lista habilitado so quando o modelo e utilizavel");
    if (dQ36) check(dQ36->isEnabled(), "Qwen3.6 habilitado no dropdown");
    c.grab("03-dropdown.png");
    if (dSmall) c.click(dSmall);  // clique em item desabilitado: nada acontece
    check(be.currentModel() == model && be.ready(), "clicar em item desabilitado nao troca o modelo");
    QTest::keyClick(win, Qt::Key_Escape);
    check(waitFor([&] { return !c.popupVisible(); }, 2000), "Escape fecha o dropdown");

    // ---- abrir sessao antiga pela lateral ----
    fprintf(stderr, "-- abrir sessao antiga (clique real) e resumo pendente\n");
    QQuickItem *it1 = c.sessionItemWithTitle(t1);
    check(it1 != nullptr, "item da sessao antiga na lateral");
    c.click(findItem(it1, "sessionOpen"));
    check(be.currentSessionId() == "20260101-100000-001", "sessao antiga aberta");
    check(be.messages()->count() == 3, "historico mostrado (3 itens: user, assistant, tool)");
    check(be.hasPendingContext(), "resumo pendente criado");
    check(!c.item("emptyState")->isVisible(), "boas-vindas nao aparece em sessao antiga com mensagens");
    check(waitFor([&] { return be.ready(); }, 150000), "agente pronto after /new");
    c.grab("04-lateral.png");

    sent.clear();
    c.typeAndEnter("Qual o assunto?");
    check(waitFor([&] { return !sent.isEmpty(); }, 3000), "mensagem enviada");
    if (!sent.isEmpty()) {
        check(sent[0].startsWith("Contexto da conversa anterior: Voce: " + t1), "1a mensagem leva o resumo na mesma linha");
        check(sent[0].endsWith("Nova mensagem: Qual o assunto?") && !sent[0].contains('\n'), "termina com 'Nova mensagem: ...', uma linha so");
    }
    QVariantMap last = be.messages()->get(3);
    check(last["kind"] == "user" && last["text"] == "Qual o assunto?", "a tela mostra so o digitado");
    check(!be.hasPendingContext(), "resumo consumido");
    check(waitFor([&] { return be.ready(); }, 300000), "turno da sessao retomada terminou");
    sent.clear();

    // ---- troca de modelo mantem o resumo pendente ----
    fprintf(stderr, "-- trocar de modelo em sessao antiga mantem o resumo\n");
    QQuickItem *it2 = c.sessionItemWithTitle("Resumir o roteiro de otimizacoes");
    check(it2 != nullptr, "item da 2a sessao antiga");
    c.click(findItem(it2, "sessionOpen"));
    check(be.hasPendingContext() && be.currentSessionId() == "20260101-090000-002", "2a sessao aberta com resumo pendente");
    check(waitFor([&] { return be.ready(); }, 150000), "pronto after /new");
    be.start(model);  // reinicia o agente (equivale a escolher outro modelo)
    check(be.loading() && be.hasPendingContext() && be.currentSessionId() == "20260101-090000-002" && be.messages()->count() == 2,
          "apos trocar: resumo, sessao e historico preservados");
    check(waitFor([&] { return be.ready(); }, 240000), "agente reiniciado e pronto");
    c.typeAndEnter("Responda apenas: ok. Nao use ferramentas.");
    check(waitFor([&] { return !sent.isEmpty(); }, 3000) && sent[0].startsWith("Contexto da conversa anterior:"),
          "resumo seguiu na 1a mensagem apos a troca de modelo");
    check(waitFor([&] { return be.ready(); }, 300000), "turno terminou");

    // ---- retomada pelo motor (.ksess: especialistas + contexto compacto) ----
    fprintf(stderr, "-- retomar sessao pelo motor\n");
    be.newChat();
    check(waitFor([&] { return be.ready(); }, 120000), "pronto apos nova conversa");
    sent.clear();
    check(be.openSession(sessReal), "abriu a sessao real");
    check(!be.hasPendingContext(), "sessao com .ksess nao usa o resumo textual");
    check(waitFor([&] { return be.ready(); }, 300000), "retomada terminou");
    check(!be.resumeInfo().isEmpty(), "aviso de retomada: " + be.resumeInfo());
    c.typeAndEnter("Responda so: ok");
    check(waitFor([&] { return !sent.isEmpty(); }, 3000) && sent[0] == "Responda so: ok", "mensagem apos retomar vai sem resumo textual");
    check(waitFor([&] { return be.ready(); }, 300000), "turno apos retomar terminou");

    // ---- parar resposta (SIGINT) ----
    fprintf(stderr, "-- parar resposta (SIGINT)\n");
    be.newChat();
    check(waitFor([&] { return be.ready(); }, 30000), "pronto apos nova conversa");
    check(be.messages()->count() == 0 && be.currentSessionId().isEmpty(), "nova conversa limpa tela e sessao");
    check(c.item("emptyState")->isVisible(), "boas-vindas volta em 'Nova conversa'");
    c.typeAndEnter("Sem usar ferramentas, escreva aqui mesmo um conto longo, de pelo menos 800 palavras, sobre um ferreiro que forja uma katana.");
    check(waitFor([&] { return be.answering() && be.messages()->lastKind() == "assistant"; }, 180000), "resposta em andamento");
    QTest::qWait(200);      // curto: as vezes o modelo encerra a resposta em poucos tokens e nao sobra o que parar
    QQuickItem *sb = c.item("sendButton");
    check(sb->property("tip").toString() == "Parar (Esc)" && sb->isEnabled(), "botao enviar virou Parar");
    c.click(sb);
    check(waitFor([&] { return be.ready(); }, 40000), "agente voltou a ficar pronto apos Parar");
    check(be.running(), "agente continua vivo apos SIGINT");
    qsizetype got = be.messages()->get(be.messages()->count() - 1)["text"].toString().size();
    check(got > 0, QString("texto parcial mantido (%1 caracteres)").arg(got));
    fprintf(stderr, "  resposta parcial: %s\n", qPrintable(be.messages()->get(be.messages()->count() - 1)["text"].toString().left(200)));

    // ---- apagar com confirmacao inline ----
    fprintf(stderr, "-- apagar sessao (cliques reais)\n");
    int before = c.sessionItems().size();
    QQuickItem *victim = c.sessionItemWithTitle("Conversa antiga sem muito assunto");
    check(victim != nullptr, "sessao a apagar visivel");
    c.click(findItem(victim, "sessionDelete"));
    QQuickItem *conf = nullptr;
    for (QQuickItem *s2 : c.sessionItems())
        if (QQuickItem *x = findItem(s2, "confirmDelete")) if (x->isVisible()) conf = x;
    check(conf != nullptr, "confirmacao inline apareceu (sem dialogo)");
    QQuickItem *cancel = findItem(victim, "cancelDelete");
    c.click(cancel);
    QTest::qWait(200);
    check(c.sessionItems().size() == before && QFileInfo::exists(dir + "/20251201-100000-006.json"), "Cancelar mantem a sessao");
    victim = c.sessionItemWithTitle("Conversa antiga sem muito assunto");
    c.click(findItem(victim, "sessionDelete"));
    c.click(findItem(victim, "confirmDelete"));
    QTest::qWait(300);
    check(c.sessionItems().size() == before - 1 && !QFileInfo::exists(dir + "/20251201-100000-006.json"), "Apagar remove da lista e do disco");

    // apagar a sessao atual limpa a tela
    QQuickItem *cur = c.sessionItemWithTitle("Resumir o roteiro de otimizacoes");
    c.click(findItem(cur, "sessionOpen"));
    check(waitFor([&] { return be.ready(); }, 300000) && be.messages()->count() >= 2, "sessao aberta antes de apagar a atual (retomada pelo motor pode recalcular)");
    cur = c.sessionItemWithTitle("Resumir o roteiro de otimizacoes");
    c.click(findItem(cur, "sessionDelete"));
    c.click(findItem(cur, "confirmDelete"));
    check(waitFor([&] { return be.messages()->count() == 0 && be.currentSessionId().isEmpty(); }, 3000), "apagar a sessao atual limpa a conversa");
    check(!QFileInfo::exists(dir + "/20260101-090000-002.json"), "arquivo da sessao atual removido");
    check(waitFor([&] { return be.ready(); }, 30000), "agente pronto de novo");

    // ---- lateral: recolher e gaveta ----
    fprintf(stderr, "-- lateral recolhivel e gaveta\n");
    QQuickItem *side = c.item("sidebar");
    check(side->x() == 0, "lateral aberta em janela larga");
    c.click(c.item("sidebarToggle"));
    check(waitFor([&] { return side->x() <= -side->width() + 1; }, 2000), "botao recolhe a lateral");
    c.click(c.item("sidebarToggle"));
    check(waitFor([&] { return side->x() >= -1; }, 2000), "botao reabre a lateral");
    win->resize(720, 600);
    QTest::qWait(500);
    check(side->x() <= -side->width() + 1, "janela estreita: lateral vira gaveta fechada");
    c.click(c.item("sidebarToggle"));
    check(waitFor([&] { return side->x() >= -1; }, 2000), "gaveta abre pelo botao");
    c.grab("05-estreita.png");
    QTest::keyClick(win, Qt::Key_Escape);
    check(waitFor([&] { return side->x() <= -side->width() + 1; }, 2000), "Escape fecha a gaveta");
    win->resize(1180, 820);

    fprintf(stderr, "== %d verificacoes ok, %d falhas\n", g_ok, g_fail);
    fprintf(stderr, "%s\n", g_fail == 0 ? "PASSOU" : "FALHOU");
    printf("%s\n", g_fail == 0 ? "PASSOU" : "FALHOU");
    return g_fail == 0 ? 0 : 1;
}

// ---- teste com motor de mentira: sem modelo, sem GPU; o motor (tools/standin-engine.sh) fala o mesmo protocolo ----
int runStandinTest(Backend &be, QQuickWindow *win, const QString &capDir)
{
    Ctx c{win, &be, capDir};
    be.setTestMode(true);     // abrir arquivo ou pasta so registra o caminho
    fprintf(stderr, "== selftest (motor de mentira): dados %s\n", qPrintable(be.sessionsDir()));
    win->resize(1180, 820);
    win->show();
    QTest::qWait(500);

    fprintf(stderr, "-- partida e especializacoes\n");
    be.autoStartDefault();
    check(waitFor([&] { return be.ready(); }, 90000), "motor de mentira pronto");
    check(waitFor([&] { return be.specsActive().size() == 2 && be.specsSkipped().size() == 1; }, 30000),
          "especializacoes: 2 em uso e 1 pulada, lidas da carga do motor");
    check(be.specsActive().contains("tools.kspec") && be.specsActive().contains("teacher.kspec"), "nomes em uso: " + be.specsActive().join(","));
    check(be.specsSkipped().value(0).startsWith("outro-base.kspec") && be.specsSkipped().value(0).contains("outro modelo base"),
          "pulada com o motivo: " + be.specsSkipped().value(0));
    c.click(c.item("appearanceButton"));
    check(waitFor([&] { QQuickItem *t = c.item("specsActive"); return t && t->isVisible() && t->property("text").toString().contains("tools.kspec"); }, 20000),
          "configuracoes listam as especializacoes em uso");
    check(c.item("specsSkipped") && c.item("specsSkipped")->isVisible() && c.item("specsSkipped")->property("text").toString().contains("outro-base.kspec"),
          "configuracoes listam as puladas");
    c.grab("20-especializacoes.png");
    QDir(be.specsDir()).removeRecursively();
    if (QQuickItem *fl = c.item("apFlick")) fl->setProperty("contentY", qMax(0.0, fl->property("contentHeight").toDouble() - fl->height()));   // o menu rola: leva o fim a vista
    QTest::qWait(100);
    c.click(c.item("specsFolder"));
    if (QQuickItem *fl = c.item("apFlick")) fl->setProperty("contentY", 0.0);
    QTest::qWait(100);
    check(QFileInfo(be.specsDir()).isDir() && be.lastOpened() == be.specsDir(), "botao cria a pasta que faltava e a abre: " + be.lastOpened());
    QTest::keyClick(win, Qt::Key_Escape);
    QTest::qWait(200);

    fprintf(stderr, "-- NOTIFY, FILE e FINDING\n");
    c.typeAndEnter("mande os arquivos");
    check(waitFor([&] { return be.ready() && be.messages()->count() >= 7; }, 60000), "pedido terminou");
    QTest::qWait(300);
    int nNotify = 0, nFile = 0, nFind = 0;
    for (int i = 0; i < be.messages()->count(); i++) {
        const QString k = be.messages()->get(i)["kind"].toString();
        nNotify += k == "notify"; nFile += k == "file"; nFind += k == "finding";
    }
    check(nNotify == 1 && nFile == 1 && nFind == 2, QString("mensagens: %1 aviso, %2 arquivo, %3 achados").arg(nNotify).arg(nFile).arg(nFind));
    QQuickItem *nl = c.item("notifyLine");
    check(nl && nl->isVisible(), "aviso aparece como linha destacada");
    QQuickItem *fc = c.item("fileCard");
    check(fc && fc->isVisible() && c.item("fileName")->property("text").toString() == "relatorio final.txt", "cartao do arquivo com o nome");
    QList<QQuickItem *> fi;
    findAll(c.root(), "findingItem", fi);
    check(fi.size() == 2 && c.item("findingsCard"), "achados: lista compacta num so cartao com 2 itens");
    c.grab("21-aviso-arquivo-achados.png");
    c.click(c.item("fileOpen"));
    check(be.lastOpened() == "/tmp/katana-standin/relatorio final.txt", "Abrir: arquivo pelo programa padrao: " + be.lastOpened());
    c.click(c.item("fileFolder"));
    check(be.lastOpened() == "/tmp/katana-standin", "Abrir pasta: " + be.lastOpened());
    if (fi.size() == 2) {
        c.click(fi[0]);
        check(be.lastOpened() == QDir(be.workspace()).filePath("src/engine/a.c"), "achado com linha abre o arquivo (relativo a pasta de trabalho): " + be.lastOpened());
        c.click(fi[1]);
        check(be.lastOpened() == "/tmp/katana-standin/b.c", "achado sem linha abre o arquivo: " + be.lastOpened());
    }
    check(be.messages()->get(be.messages()->count() - 1)["kind"] == "assistant", "pedido com resposta em texto: sem linha de parada");

    fprintf(stderr, "-- Render pelo agente: cartao de imagem logo abaixo da acao\n");
    {
        const QString rimg = QDir::homePath() + "/.standin-render-agent.png";
        QFile::remove(rimg);
        c.typeAndEnter("renderize pelo agente a vista");
        check(waitFor([&] { return be.ready() && QFileInfo(rimg).isFile(); }, 60000), "Render: o turno terminou e a imagem existe");
        QTest::qWait(500);
        int it = -1, ii = -1;
        for (int i = 0; i < be.messages()->count(); i++) {
            const QVariantMap m = be.messages()->get(i);
            if (m["kind"] == "tool" && m["name"].toString().contains("Render")) it = i;
            if (m["kind"] == "image" && m["text"].toString() == rimg) ii = i;
        }
        check(it >= 0 && ii == it + 1, QString("Render: cartao de imagem logo depois da acao (acao %1, imagem %2)").arg(it).arg(ii));
        check(ii >= 0 && be.messages()->get(ii)["name"].toString() == "stable|CPU", "Render: o cartao leva o motor e o processador (stable|CPU)");
        QQuickItem *ric = c.item("imageCard");
        check(ric && ric->isVisible(), "Render: cartao de imagem visivel");
        c.grab("22-render-pelo-agente.png");
        c.click(c.item("imageOpen"));
        check(be.lastOpened() == rimg, "Render: Abrir mostra a imagem: " + be.lastOpened());
        c.click(c.item("imageFolder"));
        check(be.lastOpened() == QDir::homePath(), "Render: Abrir pasta: " + be.lastOpened());
    }

    fprintf(stderr, "-- agente parou sem responder\n");
    c.typeAndEnter("faca algo mudo");
    check(waitFor([&] { return be.ready() && be.messages()->get(be.messages()->count() - 1)["kind"] == "stopped"; }, 60000),
          "ultimo turno so com ferramenta: linha de parada");
    QTest::qWait(300);
    QQuickItem *sl = c.item("stoppedLine"), *as = c.item("askSummary");
    check(sl && sl->isVisible() && sl->property("text").toString() == "o agente parou sem responder", "linha discreta visivel");
    check(as && as->isVisible(), "botao pedir resumo visivel");
    c.grab("22-parou-sem-responder.png");
    const int antes = be.messages()->count();
    if (as) c.click(as);
    check(waitFor([&] { return be.messages()->get(antes)["kind"] == "user" && be.messages()->get(antes)["text"].toString().contains("Resuma o que foi feito"); }, 30000),
          "pedir resumo manda a mensagem fixa");
    check(waitFor([&] { return be.ready() && be.messages()->get(be.messages()->count() - 1)["text"].toString().startsWith("Resumo:"); }, 60000),
          "o agente responde o resumo");
    QTest::qWait(300);
    check(be.messages()->get(be.messages()->count() - 1)["kind"] == "assistant" && !c.item("askSummary")->isVisible(), "depois do resumo o botao some e nao ha nova linha de parada");
    c.typeAndEnter("pergunta comum");
    check(waitFor([&] { return be.ready() && be.messages()->get(be.messages()->count() - 1)["text"].toString().startsWith("Resposta de teste"); }, 60000)
          && be.messages()->get(be.messages()->count() - 1)["kind"] == "assistant", "resposta normal nao gera linha de parada");

    // ---- plano do pedido: acoes agrupadas por passo, descricao, falha, notas do motor, mudanca do plano, resumo ----
    fprintf(stderr, "-- plano do pedido\n");
    {
        QMetaObject::invokeMethod(win, "applyTheme", Q_ARG(QVariant, QVariant(QStringLiteral("escuro"))));
        c.typeAndEnter("execute o plano");
        // durante a ultima acao (comando de 3 s): o passo 3 esta em andamento
        check(waitFor([&] { return be.progressText().startsWith("passo 3 de 3: Rodar os testes"); }, 30000),
              "progresso durante o pedido: " + be.progressText());
        QTest::qWait(300);
        check(be.progressText().contains("ações") && be.progressText().contains(" · "), "progresso com tempo e numero de acoes: " + be.progressText());
        QQuickItem *sline = c.item("statusLine");
        check(sline && sline->property("text").toString().startsWith("passo 3 de 3"), "linha de estado mostra o passo");
        QQuickItem *pv = c.item("planView");
        check(pv && pv->isVisible(), "o plano aparece na conversa");
        QList<QQuickItem *> rows;
        waitFor([&] { rows.clear(); findAll(c.item("planView"), "actionRow", rows); return !rows.isEmpty(); }, 3000);
        QQuickItem *ws = c.item("workStats");
        check(!ws && !c.item("todoHeader") && !c.item("workCard")->isVisible(), "a lista de tarefas nao aparece acima da caixa (so na conversa)");
        bool runningDesc = false;
        for (QQuickItem *r : rows)
            if (r->property("running").toBool() && r->property("title").toString() == "Rodar a suite de testes") runningDesc = true;
        check(runningDesc, "acao em andamento: a descricao e a linha principal (passo em andamento aberto)");
        check(rows.size() == 1, QString("so o passo em andamento esta aberto: %1 linha(s) de acao").arg(rows.size()));
        c.grab("30-plano-andamento-escuro.png");
        check(waitFor([&] { return be.ready() && be.messages()->get(be.messages()->count() - 1)["kind"] == "assistant"; }, 30000), "pedido do plano terminou");
        QTest::qWait(500);

        // modelo: grupos, marcas, notas escondidas
        int planId = 0, nTool = 0, nHidden = 0, from = 0;
        for (int i = 0; i < be.messages()->count(); i++)
            if (be.messages()->get(i)["kind"] == "user" && be.messages()->get(i)["text"] == "execute o plano") from = i;
        for (int i = from; i < be.messages()->count(); i++) {
            const QVariantMap m = be.messages()->get(i);
            if (m["kind"] == "plan") planId = m["plan"].toInt();
            if (m["kind"] == "tool") { nTool++; nHidden += m["vkind"] == "hidden"; }
        }
        check(planId > 0, "item do plano na conversa");
        const QVariantMap pd = be.messages()->planData(planId);
        const QVariantList steps = pd["steps"].toList();
        QStringList titles; QList<int> st, cnt;
        for (const QVariant &v : steps) { const QVariantMap m = v.toMap(); titles << m["title"].toString(); st << m["status"].toInt(); cnt << m["count"].toInt(); }
        check(steps.size() == 4 && titles == QStringList({"Ler o projeto", "Corrigir o erro de leitura", "Escrever o teste novo", "Rodar os testes"}),
              "passos: reescrito e novo mantem a ordem; o descartado fica: " + titles.join(" | "));
        check(st == QList<int>({2, 2, 3, 2}), "estados: feito, feito, descartado, feito");
        check(cnt == QList<int>({2, 2, 1, 1}), QString("as acoes ficaram sob o passo em que rodaram (inclusive o descartado): %1,%2,%3,%4").arg(cnt[0]).arg(cnt[1]).arg(cnt[2]).arg(cnt[3]));
        check(pd["done"].toInt() == 3 && pd["total"].toInt() == 3, "3 de 3 passos (o descartado nao conta)");
        check(nTool == 13 && nHidden == 12, QString("13 chamadas, 12 sob o plano (6 de gestao e 6 acoes) e 1 antes dele: %1/%2").arg(nTool).arg(nHidden));
        const QVariantList s2 = steps[1].toMap()["actions"].toList();
        const QVariantMap fail = s2.value(0).toMap();
        const auto &failItem = be.messages()->item(fail["idx"].toInt());
        check(fail["state"].toInt() == 3 && failItem.out.startsWith("error: cc: command not found"), "chamada com erro: marcada como falha");
        check(!failItem.out.contains("[katana:") && failItem.note.startsWith("[katana: 3 calls in a row failed"), "nota do motor fora da saida, guardada a parte");
        check(s2.value(1).toMap()["state"].toInt() == 2 && s2.value(1).toMap()["desc"].toString().isEmpty(), "chamada sem descricao e com sucesso: ok, sem descricao");
        check(steps[0].toMap()["actions"].toList().value(0).toMap()["desc"].toString() == "Listar os arquivos da pasta", "descricao da chamada guardada");
        check(be.progressText().startsWith("3 de 3 passos, 7 ações, "), "resumo do pedido: " + be.progressText());
        check(sline->property("text").toString() == be.progressText(), "resumo na linha de estado");
        check(!c.item("workCard")->isVisible(), "depois do pedido continua sem cartao de tarefas acima da caixa");
        // o plano na tela: passos feitos recolhidos, nenhuma acao aberta
        rows.clear(); findAll(c.item("planView"), "actionRow", rows);
        check(rows.isEmpty(), "passos feitos recolhidos em uma linha");
        QList<QQuickItem *> stepItems;
        findAll(c.item("planView"), "planStep", stepItems);
        check(stepItems.size() == 4, QString("4 linhas de passo na tela: %1").arg(stepItems.size()));
        QQuickItem *hdr = c.item("planHeader");
        check(hdr && hdr->property("text").toString().startsWith("Plano · 3 de 3 passos · 7 ações"), "cabecalho do plano: " + (hdr ? hdr->property("text").toString() : QString()));
        c.grab("31-plano-final-escuro.png");
        // abrir o passo 2: a chamada que falhou aparece com marca de falha, e a nota so no detalhe
        if (stepItems.size() == 4) {
            c.click(stepItems[1]);
            rows.clear(); findAll(c.item("planView"), "actionRow", rows);
            check(rows.size() == 2 && rows[0]->property("failed").toBool(), "passo aberto: 2 acoes, a primeira falhou");
            if (rows.size() == 2) {
                c.click(rows[0]);
                check(rows[0]->property("expanded").toBool(), "clicar na acao abre o comando e a saida");
                QTest::qWait(300);
                QQuickItem *nt = nullptr;
                for (QQuickItem *k : rows[0]->childItems()) if (k->objectName() == "actionNote") nt = k;
                QQuickItem *oo = findItem(rows[0], "actionOutput");
                check(nt && nt->isVisible() && nt->property("text").toString().contains("3 calls in a row failed") && !nt->property("text").toString().contains("[katana:"), "notas do motor so no detalhe, como legenda sem os colchetes");
                check(oo && !oo->property("text").toString().contains("[katana:") && oo->property("text").toString().startsWith("error: cc"), "a saida da ferramenta nao traz as notas");
            }
            c.grab("32-plano-passo-aberto-escuro.png");
            c.click(stepItems[1]);
        }
        // tema claro
        QMetaObject::invokeMethod(win, "applyTheme", Q_ARG(QVariant, QVariant(QStringLiteral("claro"))));
        QTest::qWait(300);
        c.grab("33-plano-final-claro.png");
        if (stepItems.size() == 4) {
            c.click(stepItems[1]);
            c.grab("34-plano-passo-aberto-claro.png");
            c.click(stepItems[1]);
        }

        // sessao gravada e restaurada: mesmo agrupamento, sem saida das ferramentas (nao e gravada)
        const QString pid = be.currentSessionId();
        Session ps;
        check(Sessoes::carregar(be.sessionsDir(), pid, &ps), "sessao com plano gravada");
        int mPlan = 0, mDesc = 0, mFail = 0, mStep = 0;
        for (const Msg &m : ps.mensagens) {
            mPlan += m.papel == "plan";
            if (m.papel == "tool") { mDesc += !m.desc.isEmpty(); mFail += m.estado == 3; mStep += m.passo > 0; }
        }
        check(mPlan == 1 && mDesc == 4 && mFail == 1 && mStep == 6, QString("sessao: plano=%1 descricoes=%2 falhas=%3 acoes sob passo=%4").arg(mPlan).arg(mDesc).arg(mFail).arg(mStep));
        be.newChat();
        QTest::qWait(300);
        check(be.openSession(pid), "reabre a sessao com o plano");
        QTest::qWait(600);
        int rPlan = 0, rHidden = 0;
        for (int i = 0; i < be.messages()->count(); i++) {
            const QVariantMap m = be.messages()->get(i);
            if (m["kind"] == "plan") rPlan = m["plan"].toInt();
            rHidden += m["vkind"] == "hidden";
        }
        const QVariantMap rd = be.messages()->planData(rPlan);
        QList<int> rcnt, rst;
        for (const QVariant &v : rd["steps"].toList()) { rcnt << v.toMap()["count"].toInt(); rst << v.toMap()["status"].toInt(); }
        check(rPlan > 0 && rcnt == QList<int>({2, 2, 1, 1}) && rst == QList<int>({2, 2, 3, 2}) && rHidden == 12, "sessao restaurada: mesmos passos, estados e acoes por passo");
        QList<QQuickItem *> rsteps;
        findAll(c.item("planView"), "planStep", rsteps);
        check(rsteps.size() == 4, "sessao restaurada: o plano aparece na conversa");
        QQuickItem *rh = c.item("planHeader");
        check(rh && QRegularExpression("^Plano · 3 de 3 passos · 7 ações · \\d+ s$").match(rh->property("text").toString()).hasMatch(), "sessao restaurada: cabecalho com o tempo do pedido: " + (rh ? rh->property("text").toString() : QString()));
        if (rsteps.size() == 4) {
            c.click(rsteps[1]);
            rows.clear(); findAll(c.item("planView"), "actionRow", rows);
            check(rows.size() == 2 && rows[0]->property("failed").toBool() && rows[0]->property("title").toString() == "Compilar e rodar o programa", "restaurada: marca de falha e descricao");
            c.grab("35-plano-restaurado-claro.png");
            c.click(rsteps[1]);
        }
        QMetaObject::invokeMethod(win, "applyTheme", Q_ARG(QVariant, QVariant(QStringLiteral("escuro"))));
    }

    // ---- Find e Symbols: verbos, resumo dos argumentos, resultado destacado, notas do motor, estado do indice ----
    fprintf(stderr, "-- Find, Symbols e estado do indice\n");
    {
        be.newChat();
        QTest::qWait(300);
        QMetaObject::invokeMethod(win, "applyTheme", Q_ARG(QVariant, QVariant(QStringLiteral("escuro"))));
        be.setIndexForTest(QString(), QString());
        c.typeAndEnter("consulte o indice do projeto");
        // o pedido dura mais de 3 s: a consulta ao `coder status` do motor de mentira acontece durante o trabalho (1a resposta: indexando 40%)
        check(waitFor([&] { return be.indexText() == QStringLiteral("índice: indexando 40%"); }, 20000), "barra: indice indexando 40% enquanto o agente trabalha: " + be.indexText());
        QQuickItem *ix = c.item("indexStatus");
        check(ix && ix->isVisible() && ix->property("text").toString() == be.indexText(), "linha de estado do indice visivel na barra de baixo");
        check(be.indexTip().contains("Arquivos: 31") && be.indexTip().contains("símbolos 40%") && be.indexTip().contains("Rastreador em execução")
              && be.indexTip().contains("Ignorados por regra: 0"), "resumo do indice (arquivos, niveis, ignorados): " + be.indexTip().replace('\n', '|'));
        check(waitFor([&] { return be.ready() && be.messages()->get(be.messages()->count() - 1)["text"].toString().startsWith("Consultei o indice"); }, 60000), "pedido do indice terminou");
        check(waitFor([&] { return be.indexText() == QStringLiteral("índice: pronto"); }, 15000), "ao terminar, uma ultima consulta: indice pronto: " + be.indexText());
        QTest::qWait(300);

        QList<QQuickItem *> rows;
        findAll(c.root(), "actionRow", rows);
        QStringList titles;
        QQuickItem *rFind = nullptr, *rFindNf = nullptr, *rSym = nullptr, *rSymNf = nullptr;
        for (QQuickItem *r : rows) {
            const QString t = r->property("title").toString();
            titles << t;
            if (t == "Procurando no projeto: ct_sb_puts") rFind = r;
            else if (t.startsWith("Procurando no projeto: \"zzqqnotthere\"")) rFindNf = r;
            else if (t == "Consultando os símbolos: callers ct_sb_puts") rSym = r;
            else if (t == "Consultando os símbolos: def nonexistent_fn em tools/glob.c") rSymNf = r;
        }
        check(rFind && rFindNf && rSym && rSymNf, "verbos e resumos de Find e Symbols: " + titles.join(" | "));
        check(titles.contains("Procurando no projeto: \"zzqqnotthere\" (refs)"), "Find mostra a consulta e o modo");
        check(titles.contains("Consultando os símbolos: flow ct_glob"), "Symbols flow: verbo e acao + nome");
        check(titles.contains("Consultando os símbolos: tree src"), "Symbols tree: verbo e acao + pasta");
        {   // o bloco [katana: context ...] do motor nao vira mensagem do usuario; so um aviso discreto
            bool blocoComoUsuario = false, aviso = false;
            for (int i = 0; i < be.messages()->count(); i++) {
                const QVariantMap mm = be.messages()->get(i);
                if (mm["kind"] == "user" && mm["text"].toString().contains("[katana:")) blocoComoUsuario = true;
                if (mm["kind"] == "notice" && mm["text"].toString().startsWith("Contexto do katana: ~640 tokens")) aviso = true;
            }
            check(!blocoComoUsuario, "bloco [katana: context ...] nao aparece como mensagem do usuario");
            check(aviso, "aviso discreto 'Contexto do katana' quando o bloco foi anexado");
        }
        for (const QString &t : titles) check(!(t.startsWith("Renomeando") || t.startsWith("Substituindo") || t.startsWith("Aplicando patch") || t.startsWith("Buscando arquivos")), "sem verbo de ferramenta removida: " + t);
        QQuickItem *grp = findItem(c.root(), "activityGroup");
        check(grp != nullptr, "grupo de acoes na conversa");
        if (grp) { grp->setProperty("userSet", true); grp->setProperty("userVal", true); }
        for (QQuickItem *r : {rFind, rFindNf, rSym, rSymNf}) if (r) { r->setProperty("userSet", true); r->setProperty("userVal", true); }
        QTest::qWait(500);
        auto outHtml = [&](QQuickItem *r) { QQuickItem *o = r ? findItem(r, "actionOutput") : nullptr; return o ? o->property("text").toString() : QString(); };
        auto outPlain = [&](QQuickItem *r) { return r ? r->property("outText").toString() : QString(); };
        check(outPlain(rFind).startsWith("Found by name or text") && outPlain(rFind).contains("[confidence high]") && outPlain(rFind).contains("called by: ct_glob")
              && outPlain(rFind).contains("links:"), "Find: resultado inteiro no cartao (confidence, called by, calls, links)");
        const QString hFind = outHtml(rFind), hSym = outHtml(rSym), hNf = outHtml(rFindNf), hSymNf = outHtml(rSymNf);
        check(hFind.contains("<html", Qt::CaseInsensitive) && hFind.contains("[confidence high]") && hFind.contains("called by:") && hFind.contains("font-weight"),
              "Find: texto em formato rico com destaques");
        check(hFind.count("color:#") > hSym.count("color:#") - 100 && hFind.count("color:#") >= 5, QString("Find: trechos coloridos (%1)").arg(hFind.count("color:#")));
        check(hSym.contains("[confidence 96 high; same name, 1 definition; line verified]"), "Symbols: [confidence N level; como foi achado] destacado inteiro");
        check(hNf.contains("NOT FOUND") && hNf.count("color:#") >= 1 && hSymNf.contains("NOT FOUND") && hSymNf.count("color:#") >= 1, "NOT FOUND colorido (Find e Symbols)");
        // o vermelho do tema (Theme.err) aparece no NOT FOUND; o verde-agua do tema (Theme.ty) no confidence high
        check(hNf.contains("#f2928b") && hFind.contains("#6fd1c2"), "cores do tema escuro: erro e confidence high");
        check(!outPlain(rSymNf).contains("[katana:") && outPlain(rSymNf).startsWith("NOT FOUND"), "nota do motor fora da saida de Symbols");
        QQuickItem *nt = findItem(rSymNf, "actionNote");
        check(nt && nt->isVisible() && nt->property("text").toString().startsWith("nota do motor") && nt->property("maximumLineCount").toInt() == 1,
              "nota longa: legenda discreta recolhida em uma linha");
        c.grab("40-find-symbols-escuro.png");
        if (nt) {
            c.click(nt);
            QTest::qWait(200);
            check(nt->property("maximumLineCount").toInt() > 1, "clicar na nota longa mostra tudo");
            c.grab("41-nota-do-motor-aberta-escuro.png");
            c.click(nt);
            check(nt->property("maximumLineCount").toInt() == 1, "clicar de novo recolhe");
        }
        QMetaObject::invokeMethod(win, "applyTheme", Q_ARG(QVariant, QVariant(QStringLiteral("claro"))));
        QTest::qWait(400);
        check(outHtml(rFindNf).contains("#b3261e") && outHtml(rFind).contains("#00796b"), "cores do tema claro: erro e confidence high");
        c.grab("42-find-symbols-claro.png");
        QMetaObject::invokeMethod(win, "applyTheme", Q_ARG(QVariant, QVariant(QStringLiteral("ide"))));
        QTest::qWait(400);
        check(outHtml(rFindNf).contains("#f48771") && outHtml(rFind).contains("#4ec9b0"), "cores do tema IDE: erro e confidence high");
        c.grab("43-find-symbols-ide.png");
        QMetaObject::invokeMethod(win, "applyTheme", Q_ARG(QVariant, QVariant(QStringLiteral("escuro"))));
    }

    // o agente morre ao receber um pedido (como a falha de carga do modelo): o motivo aparece na conversa, o app nao fica parado
    fprintf(stderr, "-- agente morre\n");
    c.typeAndEnter("morra agora");
    check(waitFor([&] { return !be.ready() && !be.answering() && be.messages()->get(be.messages()->count() - 1)["kind"] == "error"; }, 30000),
          "fim abrupto do agente: mensagem de erro na conversa");
    {
        const QString et = be.messages()->get(be.messages()->count() - 1)["text"].toString();
        check(et.contains("codigo 3") && et.contains("mapear o modelo"), "erro mostra o codigo de saida e as ultimas linhas do motor: " + et);
        QTest::qWait(300);
        QQuickItem *ei = c.item("errorText");
        check(ei && ei->isVisible() && ei->property("text").toString() == et, "cartao de erro visivel na conversa");
        c.grab("50-agente-morreu.png");
    }

    // EndConversation: o processo sai com codigo 0 e a conversa mostra o motivo, nao um erro
    fprintf(stderr, "-- agente encerra a conversa\n");
    be.start(be.currentModel());
    check(waitFor([&] { return be.ready(); }, 60000), "agente iniciado de novo");
    fprintf(stderr, "-- pedido que o proprio agente comeca (WAKE)\n");
    {
        c.typeAndEnter("agende um lembrete");
        check(waitFor([&] { return be.answering() && be.messages()->get(be.messages()->count() - 1)["kind"] == "tool"; }, 30000), "tarefa agendada: a interface volta a ficar respondendo");
        check(waitFor([&] { return be.ready() && !be.answering(); }, 30000), "tarefa agendada: o pedido termina no READY");
        bool aviso = false, parou = false;
        for (int i = 0; i < be.messages()->count(); i++) {
            const QVariantMap m = be.messages()->get(i);
            aviso |= m["kind"] == "notice" && m["text"].toString().contains("Tarefa agendada (cron 1a2b3c4d): beber agua");
            parou |= i == be.messages()->count() - 1 && m["kind"] == "stopped";
        }
        check(aviso && !parou, "tarefa agendada: aviso com a origem e o texto, sem linha de parada");
    }

    c.typeAndEnter("encerre a conversa");
    check(waitFor([&] { return !be.ready() && !be.answering(); }, 30000), "o agente saiu");
    {
        const QVariantMap m = be.messages()->get(be.messages()->count() - 1);
        check(m["kind"] == "notice" && m["text"].toString() == "O agente encerrou a conversa: o usuario pediu", "encerramento aparece como aviso: " + m["kind"].toString() + " " + m["text"].toString());
    }

    // ---- geracao de imagem: anexar (+), motor (2 opcoes), gerar (stable), FLUX indisponivel, briefing colado e falha ----
    fprintf(stderr, "-- imagem: anexar, motor, gerar\n");
    {
        const QString img = QFileInfo(be.katanaPath()).absolutePath() + "/samples/render-entrada.png";   // imagem de teste, ao lado do motor de mentira
        check(QFileInfo(img).isFile(), "imagem de teste encontrada: " + img);
        // nada de Krea, briefing, logo, professor nem botao de modo imagem na interface
        for (const char *n : {"briefButton", "briefRemove", "logoButton", "logoBoxField", "logoRemove", "teacherButton", "teacherConfig", "teacherDialog", "imageModeButton", "engine_krea", "engine_flux", "engine_stable"})
            check(!c.item(n), QString("interface sem o objeto ") + n);
        be.setImageEngine("krea");
        check(be.imageEngine() == "look", "Krea nao e aceito como acao (continua Só olhar)");
        check(!be.attachImage("/tmp/katana-standin/relatorio final.txt"), "anexar um arquivo que nao e imagem e recusado");
        check(be.errorText().contains("relatorio final.txt"), "a recusa diz qual arquivo: " + be.errorText());
        check(be.attachedImage().isEmpty() && !c.item("attachThumb")->isVisible(), "sem anexo: sem miniatura");
        check(!c.item("imageEngineBox")->isVisible(), "sem anexo: sem seletor de motor");
        check(c.item("attachButton") && c.item("attachButton")->isVisible(), "botao + de anexar visivel");
        check(be.attachImage("file://" + img) && be.attachedImage() == img, "anexar pela URL file://");
        QTest::qWait(400);
        QQuickItem *eb = c.item("imageEngineBox");
        check(c.item("attachThumb")->isVisible() && eb->isVisible(), "com anexo: miniatura e seletor de motor aparecem");
        check(eb->property("count").toInt() == 3, "o seletor tem 3 opcoes: Só olhar, Stable, FLUX");
        check(eb->property("currentText").toString() == "Só olhar (conversar)", "Só olhar (conversar) e o padrao: " + eb->property("currentText").toString());
        check(be.imageEngine() == "look", "acao padrao: so olhar");
        c.grab("60-imagem-anexada.png");
        { const QSize sz0 = win->size(); win->resize(715, sz0.height()); QTest::qWait(500);
          c.item("composerInput")->setProperty("text", "deixe o piso de madeira clara e a luz mais quente");
          c.grab("66-imagem-anexada-estreita.png");
          c.item("composerInput")->setProperty("text", "");
          win->resize(sz0); QTest::qWait(500); }
        be.setImageEngine("flux");
        QTest::qWait(200);
        check(eb->property("currentText").toString() == "FLUX (qualidade)", "FLUX (qualidade) e a terceira opcao");
        be.setImageEngine("stable");
        c.click(c.item("attachRemove"));
        check(be.attachedImage().isEmpty(), "remover o anexo");
        QTest::qWait(300);
        check(!c.item("attachThumb")->isVisible() && !eb->isVisible(), "sem anexo: miniatura e seletor somem");

        // so olhar (padrao): a mensagem vai ao agente com a imagem (@image) e NAO a `render generate`
        {
            const QString argsF = QDir::homePath() + "/.standin-render-args", lookF = QDir::homePath() + "/.standin-image-lines";
            QFile::remove(argsF); QFile::remove(lookF);
            QStringList toAgent;
            QMetaObject::Connection cn = QObject::connect(&be, &Backend::sentToAgent, [&](const QString &l) { toAgent << l; });
            be.setImageEngine("look");
            check(be.attachImage(img), "anexar para so olhar");
            // sem agente carregado: avisa para escolher um modelo e o anexo fica
            check(!be.ready() && !be.sendImage("o que e isto?") && be.attachedImage() == img && be.errorText().contains("Escolha um modelo") && toAgent.isEmpty(),
                  "sem agente: 'Escolha um modelo', anexo mantido, nada enviado: " + be.errorText());
            be.start(be.currentModel());
            check(waitFor([&] { return be.ready(); }, 240000), "agente iniciado para o teste de so olhar");
            QTest::qWait(300);
            const int nl0 = be.messages()->count();
            c.typeAndEnter("o que tem na imagem?");
            check(waitFor([&] { return toAgent.size() == 1 && be.ready(); }, 30000), "so olhar: a mensagem foi ao agente");
            check(!toAgent.isEmpty() && toAgent[0] == "@image(" + img + ") o que tem na imagem?", "linha com a marca @image e o texto: " + (toAgent.isEmpty() ? QString() : toAgent[0]));
            check(!QFileInfo::exists(argsF), "so olhar: nao chamou render generate");
            check(be.attachedImage().isEmpty(), "so olhar: o anexo e consumido");
            const QVariantMap um = be.messages()->get(nl0);
            check(um["kind"] == "user" && um["text"] == "o que tem na imagem?" && um["name"] == img, "balao do usuario guarda texto e caminho da imagem");
            QTest::qWait(400);
            { QList<QQuickItem *> ims; findAll(c.root(), "userImage", ims); check(!ims.isEmpty() && ims.last()->isVisible(), "miniatura da imagem no balao do usuario"); c.grab("68-imagem-no-balao.png"); }
            check(waitFor([&] { QFile f(lookF); return f.open(QIODevice::ReadOnly) && f.readAll().contains("@image("); }, 5000), "motor de mentira recebeu a marca @image");
            check(be.messages()->get(be.messages()->count() - 1)["text"].toString().contains("Vi a imagem render-entrada.png"), "resposta do agente sobre a imagem");
            bool noPath = false; Session s2;
            if (Sessoes::carregar(be.sessionsDir(), be.currentSessionId(), &s2)) for (const Msg &m : s2.mensagens) noPath |= m.papel == "user" && m.nome == img && m.texto == "o que tem na imagem?";
            check(noPath, "sessao guarda so o caminho da imagem na mensagem do usuario");
            // texto vazio: pedido padrao
            toAgent.clear(); be.attachImage(img);
            check(be.sendImage("") && waitFor([&] { return toAgent.size() == 1 && be.ready(); }, 30000) && toAgent[0] == "@image(" + img + ") Descreva a imagem.", "so olhar sem texto: pede para descrever");
            {   // varias imagens num pedido; nome com parenteses vai entre aspas; X remove so a sua; formato que o motor nao le vira PNG
                QTemporaryDir td;
                const QString im2 = td.filePath("praia (2) #1.png"), im3 = td.filePath("cartaz.ppm");
                QFile::copy(img, im2); QImage(img).save(im3, "PPM");
                check(be.attachImage(img) && be.attachImage(im2) && be.attachImage(im3) && be.attachedImages().size() == 3, "tres imagens anexadas");
                check(be.attachedImages().value(2).endsWith(".png"), "formato que o motor nao le e convertido para PNG");
                check(be.attachImage(img) && be.attachedImages().size() == 3, "a mesma imagem nao entra duas vezes");
                QTest::qWait(300);
                { QList<QQuickItem *> xs; findAll(c.root(), "attachRemove", xs); check(xs.size() == 3, "uma miniatura com X por imagem"); }
                c.grab("69-varias-imagens.png");
                be.removeImage(2);
                toAgent.clear();
                check(be.sendImage("compare") && waitFor([&] { return toAgent.size() == 1 && be.ready(); }, 30000)
                      && toAgent[0] == "@image(" + img + ") @image(\"" + im2 + "\") compare", "duas marcas @image na mesma linha: " + toAgent.value(0));
                QTest::qWait(400);
                { QList<QQuickItem *> ims; findAll(c.root(), "userImage", ims); int v = 0; for (QQuickItem *i : ims) v += i->isVisible(); check(v >= 3, "balao mostra as duas imagens"); c.grab("70-varias-imagens-no-balao.png"); }
                const QString ctx = Sessoes::montarContexto({{"user", "compare", img + "\n" + im2, QString()}, {"assistant", "sao iguais", QString(), QString()}});
                check(ctx.contains("@image(" + img + ") @image(\"" + im2 + "\")") && ctx.contains("[imagem render-entrada.png, praia (2) #1.png] compare"), "sessao antiga retomada: as imagens voltam ao contexto");
                check(!Sessoes::montarContexto({{"user", "x", "/nao/existe.png", QString()}}).contains("@image("), "imagem apagada do disco nao volta como marca");
            }
            // a escolha e lembrada entre anexos e em ui.ini; Stable/FLUX continuam indo ao gerador
            be.setImageEngine("flux"); be.clearImage(); be.attachImage(img);
            check(be.imageEngine() == "flux", "a escolha persiste entre anexos");
            { QSettings ui(QDir::cleanPath(be.imageDir() + "/../ui.ini"), QSettings::IniFormat); ui.sync(); check(ui.value("imagemAcao").toString() == "flux", "ui.ini guarda imagemAcao=flux"); }
            be.clearImage(); be.setImageEngine("stable");      // Stable e FLUX seguem para render generate: conferido nos testes abaixo (argumentos e nada ao agente)
            QObject::disconnect(cn);
            check(waitFor([&] { return be.ready(); }, 5000), "agente pronto depois do bloco so olhar");
            {   // mensagem no meio do ciclo (STEER): vai ao modelo na fronteira da ferramenta; STEERED tira a marca da bolha
                be.send("ciclo com pin");
                check(waitFor([&] { return be.answering(); }, 5000), "pin: agente respondendo");
                check(be.steer("pare e liste so os .md"), "pin: STEER aceito durante o ciclo");
                const int si = be.messages()->count() - 1;
                check(be.messages()->get(si)["kind"] == "user" && be.messages()->get(si)["steer"].toBool(), "pin: bolha marcada como enviada durante o ciclo");
                check(waitFor([&] { return !be.messages()->get(si)["steer"].toBool(); }, 10000), "pin: STEERED tira a marca");
                check(waitFor([&] { return be.ready(); }, 10000), "pin: o pedido terminou sem ser interrompido");
                check(!be.steer("fora do ciclo"), "pin: fora do ciclo o STEER e recusado (a mensagem vai pelo envio normal)");
            }
            {   // segredo pedido por um comando (ASKINPUT mascarado): texto direto ao motor, fora das mensagens e da sessao
                const QString secFile = QDir::homePath() + "/.standin-secret";
                const QString secret = QStringLiteral("s3gr3do-de-teste-91");
                QFile::remove(secFile);
                be.send("pede segredo");
                check(waitFor([&] { QQuickItem *f = c.item("inputField"); return f && f->isVisible(); }, 10000), "segredo: dialogo aberto pelo marcador ASKINPUT");
                QQuickItem *lbl = c.item("inputLabel");
                check(lbl && lbl->property("text").toString() == "Password for ana:", "segredo: dialogo mostra a pergunta do terminal");
                QQuickItem *cx = c.item("inputContext");
                check(cx && cx->property("text").toString().contains("Logging in to the tool service...\nPassword"), "segredo: contexto de varias linhas");
                QQuickItem *sf = c.item("inputField");
                check(sf && sf->property("echoMode").toInt() == 2, "segredo: campo mascarado (Password)");
                check(sf && sf->property("text").toString().isEmpty(), "segredo: campo vazio, sem sugestao");
                check(!c.item("inputHint0") || !c.item("inputHint0")->isVisible(), "segredo: sem sugestoes");
                if (sf) sf->setProperty("text", secret);
                QTest::qWait(300);
                c.grab("46-entrada-segredo-escuro.png");
                if (QQuickItem *sb2 = c.item("inputSend")) c.click(sb2);
                check(waitFor([&] { QFile f(secFile); return f.open(QIODevice::ReadOnly) && QString::fromUtf8(f.readAll()) == secret; }, 10000), "segredo: o texto chegou ao motor sem mudanca");
                check(waitFor([&] { return be.ready(); }, 10000), "segredo: o pedido terminou");
                bool leak = false;
                for (int i = 0; i < be.messages()->count(); i++)
                    for (const QVariant &v : be.messages()->get(i).values())
                        if (v.toString().contains(secret)) leak = true;
                check(!leak, "segredo: nenhuma mensagem guarda o texto");
                QTest::qWait(1500);       // a sessao e gravada depois do READY
                bool fleak = false;
                for (const QFileInfo &fi : QDir(be.sessionsDir()).entryInfoList(QDir::Files)) {
                    QFile f(fi.filePath());
                    if (f.open(QIODevice::ReadOnly) && f.readAll().contains(secret.toUtf8())) fleak = true;
                }
                check(!fleak, "segredo: nenhum arquivo de sessao guarda o texto");
                QFile::remove(secFile);
                be.send("pede segredo de novo");
                check(waitFor([&] { QQuickItem *f = c.item("inputField"); return f && f->isVisible(); }, 10000), "segredo: dialogo de novo");
                if (QQuickItem *cb2 = c.item("inputCancel")) c.click(cb2);
                check(waitFor([&] { QFile f(secFile); return f.open(QIODevice::ReadOnly) && f.readAll() == "cancel"; }, 10000), "segredo: Cancelar manda ASKINPUTCANCEL");
                check(waitFor([&] { return be.ready(); }, 10000), "segredo: pedido cancelado terminou");
            }
            {   // pergunta comum que o modelo passou ao usuario (ASKINPUT nao mascarado): campo aberto pre-preenchido, sugestoes clicaveis
                const QString inFile = QDir::homePath() + "/.standin-input";
                for (int pass = 0; pass < 2; pass++) {
                    QMetaObject::invokeMethod(win, "applyTheme", Q_ARG(QVariant, QVariant(QString(pass == 0 ? "claro" : "escuro"))));
                    QFile::remove(inFile);
                    be.send(pass == 0 ? "pede caminho" : "pede caminho de novo");
                    check(waitFor([&] { QQuickItem *f = c.item("inputField"); return f && f->isVisible(); }, 10000), "entrada: dialogo aberto (nao mascarado)");
                    QQuickItem *f = c.item("inputField");
                    check(f && f->property("echoMode").toInt() == 0, "entrada: campo aberto (Normal)");
                    check(f && f->property("text").toString() == "/home/ana/Downloads/Tool_16.xip", "entrada: campo pre-preenchido com a melhor dica");
                    QQuickItem *t = c.item("inputTitle");
                    check(t && t->property("text").toString() == "O comando espera uma resposta", "entrada: titulo da pergunta comum");
                    QQuickItem *cx = c.item("inputContext");
                    check(cx && cx->property("text").toString().contains("enter the path to the downloaded Tool.xip.\n\nPath to Tool.xip:"), "entrada: contexto de varias linhas");
                    QQuickItem *h1 = c.item("inputHint1"), *h2 = c.item("inputHint2");
                    check(h1 && h1->isVisible() && h2 && h2->isVisible(), "entrada: sugestoes como botoes");
                    QTest::qWait(300);
                    c.grab(pass == 0 ? "47-entrada-claro.png" : "47-entrada-escuro.png");
                    if (pass == 0) {
                        if (h1) c.click(h1);
                        check(waitFor([&] { return f->property("text").toString() == "/home/ana/Desktop/Tool.xip"; }, 3000), "entrada: clicar na sugestao preenche o campo");
                        f->setProperty("text", f->property("text").toString() + "-editado");
                        if (QQuickItem *sb = c.item("inputSend")) c.click(sb);
                        check(waitFor([&] { QFile q(inFile); return q.open(QIODevice::ReadOnly) && q.readAll() == "/home/ana/Desktop/Tool.xip-editado"; }, 10000), "entrada: a resposta editada chegou ao motor");
                    } else {
                        if (QQuickItem *cb = c.item("inputCancel")) c.click(cb);
                        check(waitFor([&] { QFile q(inFile); return q.open(QIODevice::ReadOnly) && q.readAll() == "cancel"; }, 10000), "entrada: Cancelar manda ASKINPUTCANCEL");
                    }
                    check(waitFor([&] { return be.ready(); }, 10000), "entrada: o pedido terminou");
                }
                QMetaObject::invokeMethod(win, "applyTheme", Q_ARG(QVariant, QVariant(QStringLiteral("escuro"))));
            }
            be.send("morra agora");      // volta ao estado de antes do bloco (sem agente), como os testes de geracao abaixo esperam
            check(waitFor([&] { return !be.ready() && !be.answering(); }, 30000), "agente encerrado de novo");
        }

        // gerar com o stable: nao passa pelo agente; o texto da caixa vai literal, como --brief (arquivo temporario)
        const QString argsFile = QDir::homePath() + "/.standin-render-args";
        const QString briefCopy = QDir::homePath() + "/.standin-render-brief";
        QStringList sentToAgent;
        QObject::connect(&be, &Backend::sentToAgent, [&](const QString &l) { sentToAgent << l; });
        QFile::remove(argsFile); QFile::remove(briefCopy);
        be.attachImage(img);
        const int n0 = be.messages()->count();
        const QString sid0 = be.currentSessionId();
        c.typeAndEnter("gere a recepcao realista");
        check(waitFor([&] { return be.messages()->count() > n0 + 1 && be.messages()->get(be.messages()->count() - 1)["kind"] == "image" && !be.imageBusy(); }, 30000),
              "stable: cartao de imagem na conversa");
        check(be.currentSessionId() == sid0 && be.messages()->count() >= n0 + 2, "a conversa continua na mesma sessao depois da imagem");
        QTest::qWait(500);
        const QString saida = be.messages()->get(be.messages()->count() - 1)["text"].toString();
        check(saida.startsWith(be.imageDir()) && QFileInfo(saida).isFile() && QImage(saida).width() == 320, "imagem gravada em ~/.katana/desktop/imagens: " + saida);
        check(be.messages()->get(be.messages()->count() - 2)["kind"] == "user" && sentToAgent.isEmpty(), "o texto aparece como mensagem do usuario e nao vai ao agente");
        check(be.attachedImage().isEmpty(), "o anexo e consumido no envio");
        { QFile f(argsFile); QString ra; if (f.open(QIODevice::ReadOnly)) ra = QString::fromUtf8(f.readAll()); const QStringList rl = ra.split('\n');
          check(rl.contains("--brief") && !rl.contains("--nl") && !rl.contains("--logo"), "texto curto: vai literal como --brief, sem --nl");
          { QFile bfc(briefCopy); QString b0; if (bfc.open(QIODevice::ReadOnly)) b0 = QString::fromUtf8(bfc.readAll()); check(b0 == "gere a recepcao realista", "o arquivo --brief tem o texto da caixa, byte a byte, sem acrescimo"); }
          { const int si = rl.indexOf("--steps"); check(rl.contains("--control") && rl.contains("--control-scale") && si >= 0 && rl[si + 1] == "20", "stable: ControlNet pelas bordas da vista, --steps 20 (o padrao)"); }
          const int zi = rl.indexOf("--size"); check(be.imageSize() == 1024 && zi >= 0 && rl[zi + 1].split('x')[0].toInt() >= 320, "1024 (o menor) e o padrao e vai em --size: " + (zi >= 0 ? rl[zi + 1] : QString())); }
        QQuickItem *ic = c.item("imageCard");
        check(ic && ic->isVisible() && c.item("imagePic") && c.item("imagePic")->isVisible(), "cartao de imagem visivel");
        c.grab("61-imagem-gerada.png");
        c.click(c.item("imageOpen"));
        check(be.lastOpened() == saida, "Abrir: imagem pelo programa padrao: " + be.lastOpened());
        c.click(c.item("imageFolder"));
        check(be.lastOpened() == be.imageDir(), "Abrir pasta: " + be.lastOpened());
        bool gravada = false;   // a sessao guarda o caminho da imagem, nao um texto longo
        Session ss;
        if (Sessoes::carregar(be.sessionsDir(), be.currentSessionId(), &ss)) for (const Msg &m : ss.mensagens) gravada |= m.papel == "image" && m.texto == saida;
        check(gravada, "sessao grava o caminho da imagem");

        // texto longo colado na propria caixa: tambem literal, como --brief (arquivo temporario com o texto exato)
        const QString brief = "MATERIAIS\n- \"Arenito\": material, repeticao do padrao 275x184 cm (aproximadamente 7% da moldura)\nREGRAS\n- manter a camera";
        QFile::remove(argsFile); QFile::remove(briefCopy);
        be.attachImage(img);
        const int n1 = be.messages()->count();
        c.item("composerInput")->setProperty("text", brief);          // como se tivesse sido colado
        QTest::keyClick(win, Qt::Key_Return);
        check(waitFor([&] { return be.messages()->count() > n1 + 1 && !be.imageBusy(); }, 30000), "briefing colado: terminou");
        QTest::qWait(300);
        { QFile f(argsFile); QString ra; if (f.open(QIODevice::ReadOnly)) ra = QString::fromUtf8(f.readAll()); const QStringList rl = ra.split('\n');
          check(rl.contains("--brief") && !rl.contains("--nl"), "texto colado: vai como --brief, sem --nl");
          const int i = rl.indexOf("--brief");
          check(i >= 0 && i + 1 < rl.size() && rl[i + 1].endsWith(".md") && !QFileInfo::exists(rl[i + 1]), "o arquivo temporario do briefing e removido ao fim"); }
        { QFile f(briefCopy); QString bc; if (f.open(QIODevice::ReadOnly)) bc = QString::fromUtf8(f.readAll());
          check(bc.trimmed() == brief, "o arquivo --brief tinha o texto colado"); }
        check(be.messages()->get(be.messages()->count() - 1)["kind"] == "image", "briefing colado: cartao de imagem");

        // FLUX: ainda indisponivel (codigo 3): aviso amigavel, sem cartao de erro e sem a palavra WIP
        be.setImageEngine("flux");
        be.attachImage(img);
        const int antes = be.messages()->count();
        c.typeAndEnter("gere com flux");
        check(waitFor([&] { return be.messages()->count() > antes + 1 && !be.imageBusy(); }, 30000), "flux: terminou");
        QTest::qWait(400);
        const QVariantMap w = be.messages()->get(be.messages()->count() - 1);
        check(w["kind"] == "image" && w["text"].toString().isEmpty() && !w["out"].toString().isEmpty() && !w["out"].toString().contains("WIP") && w["name"] == "flux", "flux: aviso de motor indisponivel, sem erro e sem WIP");
        { QList<QQuickItem *> notes; findAll(c.root(), "imageNote", notes); check(!notes.isEmpty() && notes.last()->isVisible(), "aviso visivel"); c.grab("62-motor-indisponivel.png"); }

        // FLUX com a placa escolhida: o cartao diz quem processou (CUDA)
        be.setImageBackend("cuda");
        be.setImageSize(768); check(be.imageSize() == 1024, "576/768 nao existem mais: o menor e 1024");
        be.setImageSize(1600); check(be.imageSize() == 1600, "escolher 1600"); be.setImageSize(1024);
        check(be.imageSteps() == 4, "passos do FLUX: 4 e o padrao");
        be.setImageSteps(9); check(be.imageSteps() == 4, "passos invalidos sao recusados");
        be.setImageSteps(8); check(be.imageSteps() == 8, "escolher 8 passos");
        check(be.stableSteps() == 20, "passos do Stable: 20 e o padrao");
        be.setStableSteps(7); check(be.stableSteps() == 20, "passos invalidos do Stable sao recusados");
        be.setStableSteps(40); check(be.stableSteps() == 40, "escolher 40 passos do Stable");
        be.setStableSteps(20);
        check(be.stableStrength() == 0, "fidelidade a vista: automatica e o padrao");
        be.setStableStrength(33); check(be.stableStrength() == 0, "fidelidade invalida e recusada");
        be.setStableStrength(55); check(be.stableStrength() == 55, "escolher fidelidade 55%");
        be.setStableStrength(0);
        be.setImageEngine("flux");
        be.attachImage(img);
        const int antesC = be.messages()->count();
        c.typeAndEnter("gere com flux na placa");
        check(waitFor([&] { return be.messages()->count() > antesC + 1 && !be.imageBusy(); }, 30000), "flux na placa: terminou");
        QTest::qWait(400);
        check(be.messages()->get(be.messages()->count() - 1)["name"] == "flux|CUDA", "cartao do FLUX indica CUDA");
        { QList<QQuickItem *> tt; findAll(c.root(), "imageTitle", tt); check(!tt.isEmpty() && tt.last()->property("text").toString().contains("CUDA"), "titulo do cartao mostra CUDA"); c.grab("67-imagem-cuda.png"); }
        { QFile f(argsFile); QString ra; if (f.open(QIODevice::ReadOnly)) ra = QString::fromUtf8(f.readAll()); const QStringList rl = ra.split('\n'); const int i = rl.lastIndexOf("--steps");
          check(i >= 0 && i + 1 < rl.size() && rl[i + 1] == "8", "flux: --steps 8 chega ao motor"); }
        be.setImageSteps(4);
        // Stable com a placa escolhida: a linha "[stable] usado: unet=cuda vae=cuda" vira o cartao "Stable · CUDA"
        be.setImageEngine("stable");
        be.attachImage(img);
        const int antesS = be.messages()->count();
        c.typeAndEnter("gere com stable na placa");
        check(waitFor([&] { return be.messages()->count() > antesS + 1 && !be.imageBusy(); }, 30000), "stable na placa: terminou");
        QTest::qWait(400);
        check(be.messages()->get(be.messages()->count() - 1)["name"] == "stable|CUDA", "cartao do Stable indica CUDA");
        be.setImageBackend("auto");

        // falha do stable: cartao de erro
        be.setImageEngine("stable");
        be.attachImage(img);
        c.typeAndEnter("falhe agora");
        check(waitFor([&] { return !be.imageBusy() && be.messages()->get(be.messages()->count() - 1)["kind"] == "error"; }, 30000), "falha do stable: cartao de erro");
        check(be.messages()->get(be.messages()->count() - 1)["text"].toString().contains("codigo 2"), "erro traz o codigo de saida");
        c.grab("63-imagem-erro.png");
        be.clearImage();

        // briefing acima do limite: o motor recusa (nada cortado, nada gerado) e o cartao vermelho mostra o erro dele, como veio
        QFile::remove(argsFile);
        be.attachImage(img);
        const int antesL = be.messages()->count();
        c.typeAndEnter("estoure o limite do briefing");
        check(waitFor([&] { return !be.imageBusy() && be.messages()->count() > antesL + 1 && be.messages()->get(be.messages()->count() - 1)["kind"] == "error"; }, 30000), "briefing acima do limite: cartao de erro");
        check(be.messages()->get(be.messages()->count() - 1)["text"].toString() == "error: the brief has 812 tokens, the limit for stable is 504 (about 350 words): shorten it and send it again", "o cartao mostra o erro do motor, so ele, sem codigo de saida");
        { QFile f(argsFile); QString ra; if (f.open(QIODevice::ReadOnly)) ra = QString::fromUtf8(f.readAll()); check(ra.contains("--brief") && !ra.contains("--nl"), "o texto da caixa foi literal (--brief), sem --nl"); }
        be.clearImage();

        // a imagem feita aqui e o pedido seguinte: o agente sai para liberar a placa, volta, e recebe o arquivo antes da mensagem
        {
            const QString cmds = QDir::homePath() + "/.standin-image-cmds";
            QFile::remove(cmds);
            be.start(be.currentModel());
            check(waitFor([&] { return be.ready(); }, 240000), "imagem e depois texto: agente pronto");
            be.setImageEngine("stable");
            be.attachImage(img);
            // a ultima imagem da conversa (depois dela pode vir o aviso da retomada); vazio se nao ha
            auto ultima = [&] {
                for (int i = be.messages()->count() - 1; i >= 0; i--)
                    if (be.messages()->get(i)["kind"] == "image") return be.messages()->get(i)["text"].toString();
                return QString();
            };
            const QString antesT = ultima();
            c.typeAndEnter("uma torre ao entardecer");
            check(waitFor([&] { return !be.imageBusy() && be.ready() && ultima() != antesT; }, 60000), "imagem e depois texto: imagem pronta e agente de volta");
            const QString feita = ultima();
            sentToAgent.clear();
            c.typeAndEnter("agora mais escuro");
            check(waitFor([&] { return sentToAgent.size() == 1 && be.ready(); }, 30000), "imagem e depois texto: a mensagem foi ao agente");
            auto ler = [&] { QFile f(cmds); return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString(); };
            check(!feita.isEmpty() && ler().endsWith(feita + "\n"), "o agente recebeu o arquivo da imagem antes do pedido: " + ler());
            c.typeAndEnter("e com chuva");
            check(waitFor([&] { return sentToAgent.size() == 2 && be.ready(); }, 30000), "segundo pedido foi ao agente");
            check(ler().count(feita + "\n") == 1, "a mesma imagem nao e mandada duas vezes");
        }

        // processamento da imagem: nas configuracoes (engrenagem), 4 opcoes, gravado no ui.ini
        check(be.imageBackend() == "auto", "Auto e o padrao");
        c.click(c.item("appearanceButton"));
        if (QQuickItem *h = c.item("sec_proc")) c.click(h);   // o menu e um acordeao: abre a secao de processamento
        check(waitFor([&] { QQuickItem *t = c.item("backend_cuda"); return t && t->isVisible(); }, 5000), "configuracoes abrem com as opcoes de processamento");
        check(c.item("backend_auto")->isVisible() && c.item("backend_cuda")->isVisible() && c.item("backend_vulkan")->isVisible() && c.item("backend_cpu")->isVisible(), "configuracoes: Auto, CUDA, Vulkan e CPU");
        c.grab("65-configuracoes-processamento.png");
        c.click(c.item("backend_vulkan"));
        check(be.imageBackend() == "vulkan", "escolher Vulkan");
        { QSettings ui(QDir::cleanPath(be.imageDir() + "/../ui.ini"), QSettings::IniFormat); ui.sync();
          check(ui.value("imagemBackend").toString() == "vulkan", "ui.ini guarda imagemBackend=vulkan"); }
        c.click(c.item("backend_cpu"));
        check(be.imageBackend() == "cpu", "escolher CPU");
        c.click(c.item("backend_auto"));
        check(be.imageBackend() == "auto", "voltar para Auto");
        check(!c.item("teacherConfig"), "configuracoes sem a secao do professor");
        QTest::keyClick(win, Qt::Key_Escape);
        QTest::qWait(200);
    }

    fprintf(stderr, "== %d verificacoes ok, %d falhas\n", g_ok, g_fail);
    fprintf(stderr, "%s\n", g_fail == 0 ? "PASSOU" : "FALHOU");
    printf("%s\n", g_fail == 0 ? "PASSOU" : "FALHOU");
    return g_fail == 0 ? 0 : 1;
}

// Previas do estudio e visualizador 3D: motor de mentira que manda o marcador STUDIO, arquivos de verdade e OpenGL (Xvfb serve)
int runStudioTest(Backend &be, QQuickWindow *win, const QString &capDir, const QString &samples, const QString &engine)
{
    g_ok = g_fail = 0;
    Ctx c{win, &be, capDir};
    be.setTestMode(true);
    QTest::qWait(300);
    const QDir dir(samples);
    qputenv("STANDIN_STUDIO", dir.absolutePath().toUtf8());
    be.start(QFileInfo(be.modelsDir() + "/Qwen4-35B-A3B-standin.gguf").fileName());
    check(waitFor([&] { return be.ready(); }, 30000), "agente de mentira pronto");
    auto view = [&] { return c.item("view3d"); };
    auto eye = [&] { return view()->property("eye").value<QVector3D>(); };
    auto drawn = [&] { return waitFor([&] { return view() && view()->property("drawn").toBool(); }, 90000); };
    auto cards = [&] { QList<QQuickItem *> l; findAll(c.root(), "studioCard", l); return l; };
    auto cardOf = [&](const QString &s) -> QQuickItem * { for (QQuickItem *k : cards()) if (k->property("paths").toString().contains("/" + s + "/")) return k; return nullptr; };
    // leva os botoes do cartao para a vista antes de clicar
    auto show = [&](QQuickItem *k) {
        QQuickItem *lv = c.item("messageList"), *in = lv->property("contentItem").value<QQuickItem *>();
        lv->setProperty("contentY", k->mapToItem(in, QPointF(0, k->height())).y() - lv->height() * 0.6);
        QTest::qWait(300);
    };
    // cores diferentes numa faixa do meio da janela: uma tela vazia ou de uma cor so nao passa
    auto colors = [&] { const QImage im = win->grabWindow(); QSet<QRgb> s; for (int y = im.height() / 3; y < im.height() * 2 / 3; y += 4) for (int x = im.width() / 2; x < im.width() * 5 / 6; x += 4) s.insert(im.pixel(x, y) & 0xfff0f0f0); return s.size(); };

    fprintf(stderr, "-- cartao do estudio\n");
    const QStringList sets = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    check(!sets.isEmpty(), "pastas de amostra: " + sets.join(", "));
    for (const QString &s : sets) {
        const int n = be.messages()->count();
        c.typeAndEnter("estudio " + s);
        check(waitFor([&] { return be.ready() && be.messages()->count() > n + 2; }, 60000), s + ": pedido terminou");
        int at = -1;
        for (int i = n; i < be.messages()->count(); i++) if (be.messages()->get(i)["kind"] == "studio") at = i;
        check(at > n && be.messages()->get(at - 1)["kind"] == "tool", s + ": cartao logo depois da acao");
        QQuickItem *card = nullptr;
        check(waitFor([&] { card = cardOf(s); QQuickItem *p = findItem(card, "studioPicture"); return p && p->property("status").toInt() == 1 && p->isVisible() && p->height() > 40; }, 90000), s + ": a previa aparece na conversa");
        QTest::qWait(500);
        c.grab("70-cartao-" + s + ".png");
        QQuickItem *b = card ? findItem(card, "studioView3d") : nullptr;
        check(b && b->isVisible(), s + ": botao Ver em 3D");
        if (!b) continue;
        show(card);      // a miniatura que acabou de chegar pode ter mexido na lista
        c.click(b);
        check(drawn(), s + ": o visualizador desenhou o modelo");
        if (!view()) continue;
        fprintf(stderr, "  %s\n", qPrintable(c.item("viewerInfo")->property("text").toString()));
        check(colors() > 12, s + QString(": a tela tem o modelo (%1 cores)").arg(colors()));
        c.grab("71-girar-" + s + ".png");
        const QPoint mid = center(view());
        QVector3D a = eye();
        QTest::mousePress(win, Qt::LeftButton, Qt::NoModifier, mid);
        for (int i = 1; i <= 10; i++) { QTest::mouseMove(win, mid + QPoint(i * 16, i * 4)); QTest::qWait(10); }
        QTest::mouseRelease(win, Qt::LeftButton, Qt::NoModifier, mid + QPoint(160, 40));
        check((eye() - a).length() > 0.05f, s + ": arrastar gira");
        a = eye();
        QTest::wheelEvent(win, mid, QPoint(0, 360));
        QTest::qWait(100);
        check((eye() - a).length() > 0.05f, s + ": a roda aproxima");
        c.grab("72-girado-" + s + ".png");
        c.click(c.item("viewerMode_walk"));
        QTest::qWait(600);
        a = eye();
        c.grab("73-andar-" + s + ".png");
        QTest::keyPress(win, Qt::Key_W);
        auto walked = [&] { return std::hypot(eye().x() - a.x(), eye().z() - a.z()); };
        waitFor([&] { return walked() > 3.f; }, 20000);
        QTest::keyRelease(win, Qt::Key_W);
        QTest::qWait(200);
        const float w = walked();
        fprintf(stderr, "  andou %.2f m, altura %.2f -> %.2f\n", double(w), double(a.y()), double(eye().y()));
        check(w > 0.5f, s + ": W anda");
        c.grab("74-andou-" + s + ".png");
        c.click(c.item("viewerMode_fly"));
        a = eye();
        QTest::keyPress(win, Qt::Key_E);
        waitFor([&] { return eye().y() > a.y() + 2.f; }, 20000);
        QTest::keyRelease(win, Qt::Key_E);
        check(eye().y() > a.y() + 0.5f, s + ": E sobe voando");
        c.click(c.item("viewerFolder"));
        check(QFileInfo(be.lastOpened()).isDir(), s + ": Abrir pasta: " + be.lastOpened());
        QTest::keyClick(win, Qt::Key_Escape);
        check(waitFor([&] { return !c.item("viewer3d"); }, 20000), s + ": Esc fecha o visualizador");
        if (QQuickItem *x = c.item("viewerClose")) { c.click(x); QTest::qWait(500); }      // o resto do teste segue
    }

    fprintf(stderr, "-- exportar para FiveM\n");
    if (!engine.isEmpty() && !cards().isEmpty()) {
        const QString fake = be.katanaPath(), models = be.modelsDir();
        be.testRedirect(engine, models);
        for (const QString &s : sets) {
            QQuickItem *card = cardOf(s);
            if (!card) continue;
            show(card);
            const QString glb = card->property("set").toMap()["main"].toString(), kind = be.fivemKind(glb);
            if (glb.isEmpty()) continue;
            c.click(findItem(card, "studioView3d"));
            check(drawn(), "visualizador de " + QFileInfo(glb).fileName());
            c.click(c.item("viewerExport"));
            QTest::qWait(200);
            QQuickItem *vw = c.item("viewer3d");
            if (kind == "interior") {
                c.click(findItem(vw, "fivemGo"));
                check(!be.exportBusy() && !be.exportResult()["ok"].toBool() && be.exportResult()["text"].toString().contains("lugar no mapa"), "interior sem lugar: a tela pede o lugar");
                findItem(vw, "fivemPlace")->setProperty("text", "1520.5,3100.0,40.2,90");
            }
            c.click(findItem(vw, "fivemGo"));
            check(waitFor([&] { return !be.exportBusy() && be.exportResult()["glb"] == glb; }, 300000), "exportacao terminou (" + kind + ")");
            const QString out = be.exportResult()["folder"].toString();
            check(be.exportResult()["ok"].toBool() && QFileInfo(out + "/fxmanifest.lua").isFile(), "recurso com fxmanifest.lua: " + out);
            if (!be.exportResult()["ok"].toBool()) fprintf(stderr, "%s\n", qPrintable(be.exportResult()["text"].toString()));
            QTest::qWait(300);
            c.grab("75-fivem-" + QFileInfo(glb).completeBaseName() + ".png");
            if (QQuickItem *b = findItem(vw, "fivemFolder"); b && b->isVisible()) { c.click(b); check(be.lastOpened() == out, "abre a pasta do recurso"); }
            c.click(c.item("viewerClose"));
            QTest::qWait(200);
        }
        be.testRedirect(fake, models);
    }

    fprintf(stderr, "-- conversa gravada\n");
    const QString id = be.currentSessionId();
    Session ss;
    int saved = 0;
    if (Sessoes::carregar(be.sessionsDir(), id, &ss)) for (const Msg &m : ss.mensagens) saved += m.papel == "studio";
    check(saved == sets.size(), QString("a sessao guarda os %1 cartoes").arg(saved));
    be.newChat();
    waitFor([&] { return be.ready() && cards().isEmpty(); }, 20000);
    check(waitFor([&] { return be.openSession(id); }, 20000), "a conversa gravada abre");
    int back = 0;
    for (int i = 0; i < be.messages()->count(); i++) back += be.messages()->get(i)["kind"] == "studio";
    check(back == sets.size(), QString("reabrir a conversa traz os cartoes de volta (%1)").arg(back));
    check(waitFor([&] { QQuickItem *k = cardOf(sets.last()), *p = k ? findItem(k, "studioPicture") : nullptr; return p && p->isVisible() && p->height() > 40; }, 60000), "o ultimo cartao aparece com a previa guardada");
    fprintf(stderr, "  cartoes criados pela lista: %d\n", int(cards().size()));
    c.grab("76-reaberta.png");

    fprintf(stderr, "== %d verificacoes ok, %d falhas\n", g_ok, g_fail);
    printf("%s\n", g_fail == 0 ? "PASSOU" : "FALHOU");
    return g_fail == 0 ? 0 : 1;
}

// monta um .glb pequeno: uma tira presa em dois ossos e quatro clipes de conta conhecida
static bool writeAnimSample(const QString &path)
{
    QByteArray bin;
    QJsonArray views, acc;
    auto put = [&](const std::vector<float> &f, const char *type, int comps) {
        views.append(QJsonObject{{"buffer", 0}, {"byteOffset", double(bin.size())}, {"byteLength", double(f.size() * 4)}});
        bin.append(reinterpret_cast<const char *>(f.data()), qsizetype(f.size() * 4));
        acc.append(QJsonObject{{"bufferView", views.size() - 1}, {"componentType", 5126}, {"count", int(f.size()) / comps}, {"type", type}});
        return int(acc.size()) - 1;
    };
    const float h = std::sqrt(0.5f);
    const int pos = put({0, 0, 0, 0.1f, 0, 0, 0, 2, 0}, "VEC3", 3), jo = put({0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0}, "VEC4", 4), we = put({1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0}, "VEC4", 4),
              ibm = put({1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -1, 0, 1}, "MAT4", 16),
              t01 = put({0, 1}, "SCALAR", 1), rot = put({0, 0, 0, 1, 0, 0, h, h}, "VEC4", 4), mv = put({0, 0, 0, 2, 0, 0}, "VEC3", 3),
              cub = put({0, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 0}, "VEC3", 3), big = put({1, 1, 1, 3, 3, 3}, "VEC3", 3);
    // JOINTS_0 em ponto flutuante nao vale no formato: troca por bytes
    views[jo] = QJsonObject{{"buffer", 0}, {"byteOffset", double(bin.size())}, {"byteLength", 12}};
    bin.append(QByteArray::fromHex("000000000000000001000000"));
    acc[jo] = QJsonObject{{"bufferView", jo}, {"componentType", 5121}, {"count", 3}, {"type", "VEC4"}};
    auto clip = [&](const char *name, int node, const char *what, int values, const char *ip) {
        return QJsonObject{{"name", name}, {"channels", QJsonArray{QJsonObject{{"sampler", 0}, {"target", QJsonObject{{"node", node}, {"path", what}}}}}},
                           {"samplers", QJsonArray{QJsonObject{{"input", t01}, {"output", values}, {"interpolation", ip}}}}};
    };
    const QJsonObject extras{{"motion", QJsonObject{{"braco_gira", QJsonObject{{"weapon", "vara"}, {"event", 0.5}, {"loop", false}}}}},
                             {"life", QJsonObject{{"weapons", QJsonArray{QJsonObject{{"name", "vara"}, {"bone", "ponta"}, {"hand", QJsonArray{0, 0.5, 0, 0, 0, 0, 1}}, {"holster_bone", "base"}, {"holster", QJsonArray{0.25, 0, 0, 0, 0, 0, 1}}, {"draw", "braco_gira"}}}}}}};
    const QJsonObject j{{"asset", QJsonObject{{"version", "2.0"}}}, {"scene", 0}, {"scenes", QJsonArray{QJsonObject{{"nodes", QJsonArray{0}}}}},
        {"nodes", QJsonArray{QJsonObject{{"name", "raiz"}, {"children", QJsonArray{1, 3}}, {"extras", extras}}, QJsonObject{{"name", "base"}, {"children", QJsonArray{2}}},
                             QJsonObject{{"name", "ponta"}, {"translation", QJsonArray{0, 1, 0}}}, QJsonObject{{"name", "corpo"}, {"mesh", 0}, {"skin", 0}}}},
        {"skins", QJsonArray{QJsonObject{{"joints", QJsonArray{1, 2}}, {"inverseBindMatrices", ibm}}}},
        {"meshes", QJsonArray{QJsonObject{{"primitives", QJsonArray{QJsonObject{{"attributes", QJsonObject{{"POSITION", pos}, {"JOINTS_0", jo}, {"WEIGHTS_0", we}}}}}}}}},
        {"animations", QJsonArray{clip("braco_gira", 1, "rotation", rot, "LINEAR"), clip("salto", 1, "translation", mv, "STEP"), clip("braco_curva", 1, "translation", cub, "CUBICSPLINE"), clip("cresce", 1, "scale", big, "LINEAR")}},
        {"accessors", acc}, {"bufferViews", views}, {"buffers", QJsonArray{QJsonObject{{"byteLength", double(bin.size())}}}}};
    QByteArray js = QJsonDocument(j).toJson(QJsonDocument::Compact);
    while (js.size() % 4) js.append(' ');
    auto u32 = [](quint32 v) { QByteArray b(4, 0); qToLittleEndian(v, b.data()); return b; };
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(u32(0x46546C67) + u32(2) + u32(quint32(28 + js.size() + bin.size())) + u32(quint32(js.size())) + u32(0x4E4F534A) + js + u32(quint32(bin.size())) + u32(0x004E4942) + bin) > 0;
}

int runAnimTest(const QString &glb)
{
    g_ok = g_fail = 0;
    QTemporaryDir tmp;
    const std::atomic_bool stop{false};
    const QString sample = tmp.filePath("amostra.glb");
    check(writeAnimSample(sample), "amostra escrita");
    const auto m = GlbModel::load(sample, GlbModel::Whole, stop);
    check(m->error.isEmpty() && m->clips.size() == 4, QString("4 clipes lidos (%1) %2").arg(m->clips.size()).arg(m->error));
    auto idOf = [](const GlbModel &g, const QString &n) { for (size_t i = 0; i < g.clips.size(); i++) if (g.clips[i].name == n) return int(i); return -1; };
    auto nodeOf = [](const GlbModel &g, const QString &n) { for (size_t i = 0; i < g.nodes.size(); i++) if (g.nodes[i].name == n) return int(i); return -1; };
    std::vector<QMatrix4x4> w;
    auto at = [&](const char *clip, float t, const char *bone, QVector3D want) {
        const int c = idOf(*m, clip), b = nodeOf(*m, bone);
        if (c < 0 || b < 0) { check(false, QString("%1 / %2 existe").arg(clip, bone)); return; }
        m->pose(c, t, &w);
        const QVector3D p = w[size_t(b)].column(3).toVector3D();
        check((p - want).length() < 1e-4f, QString("%1 em t=%2: %3 em (%4, %5, %6)").arg(clip).arg(double(t)).arg(bone).arg(double(p.x()), 0, 'f', 4).arg(double(p.y()), 0, 'f', 4).arg(double(p.z()), 0, 'f', 4));
    };
    const float h = std::sqrt(0.5f);
    at("braco_gira", 0, "ponta", {0, 1, 0});
    at("braco_gira", 0.5f, "ponta", {-h, h, 0});              // 45 graus em volta de z
    at("braco_gira", 1, "ponta", {-1, 0, 0});
    at("salto", 0.99f, "ponta", {0, 1, 0});                    // STEP: so muda na chave
    at("salto", 1, "ponta", {2, 1, 0});
    at("braco_curva", 0.5f, "ponta", {1.375f, 1, 0});         // 2 * 0,5 + 3 * 0,125
    at("cresce", 0.5f, "ponta", {0, 2, 0});
    at("cresce", 9, "ponta", {0, 3, 0});                       // depois do fim fica na ultima chave
    if (m->clips.size() == 4) {
        check(m->clips[0].name == "braco_gira" && m->clips[1].name == "braco_curva" && m->clips[1].family == "braco" && m->clips[2].family == "outros", "agrupados pelo comeco do nome");
        const int c = idOf(*m, "braco_gira");
        m->pose(c, 1, &w);
        const auto &sk = m->skin[2];                           // o vertice de cima segue a ponta: a mesma conta que a placa faz
        const auto &b = m->bones[sk.j[0]];
        const QVector3D p = (w[size_t(b.first)] * b.second).map(QVector3D(sk.p[0], sk.p[1], sk.p[2]));
        check((p - QVector3D(-2, 0, 0)).length() < 1e-4f, "a pele acompanha o osso");
        auto held = m->held(c, 1, w);
        check(held.size() == 1 && held[0].file == "vara" && (held[0].at.column(3).toVector3D() - QVector3D(-1.5f, 0, 0)).length() < 1e-4f, "arma na mao depois do evento");
        m->pose(c, 0, &w); held = m->held(c, 0, w);
        check(held.size() == 1 && (held[0].at.column(3).toVector3D() - QVector3D(0.25f, 0, 0)).length() < 1e-4f, "arma guardada antes do evento");
    }
    if (!glb.isEmpty()) {
        QElapsedTimer t;
        t.start();
        const auto g = GlbModel::load(glb, GlbModel::Whole, stop);
        check(g->error.isEmpty() && !g->clips.empty(), QString("%1: %2 movimentos, %3 ossos, lido em %4 ms %5").arg(QFileInfo(glb).fileName()).arg(g->clips.size()).arg(g->bones.size()).arg(t.elapsed()).arg(g->error));
        QString fam;
        QStringList names;
        for (const GlbClip &c : g->clips) { if (c.family != fam) { if (!names.isEmpty()) printf("%s: %s\n", qPrintable(fam), qPrintable(names.join(", "))); names.clear(); fam = c.family; } names << QString("%1 (%2 s%3)").arg(c.name).arg(double(c.time), 0, 'f', 2).arg(c.weapon.isEmpty() ? QString() : ", " + c.weapon); }
        printf("%s: %s\n", qPrintable(fam), qPrintable(names.join(", ")));
        for (const GlbArm &a : g->arms) if (a.hand >= 0) {      // para conferir com outro leitor
            for (size_t i = 0; i < g->clips.size(); i++) if (g->clips[i].weapon == a.name) {
                const float x = g->clips[i].time * 0.37f;
                g->pose(int(i), x, &w);
                const QVector3D p = w[size_t(a.hand)].column(3).toVector3D();
                printf("OSSO %s %.6f %s %.5f %.5f %.5f\n", qPrintable(g->clips[i].name), double(x), qPrintable(g->nodes[size_t(a.hand)].name), double(p.x()), double(p.y()), double(p.z()));
                break;
            }
        }
        t.restart();
        const int n = 1000;
        for (int i = 0; i < n && !g->clips.empty(); i++) g->pose(i % int(g->clips.size()), 0.3f, &w);
        fprintf(stderr, "  pose: %.3f ms cada\n", double(t.nsecsElapsed()) * 1e-6 / n);
    }
    fprintf(stderr, "== %d verificacoes ok, %d falhas\n", g_ok, g_fail);
    printf("%s\n", g_fail == 0 ? "PASSOU" : "FALHOU");
    return g_fail == 0 ? 0 : 1;
}

int runViewerTest(Backend &be, QQuickWindow *win, const QString &capDir, const QString &glb)
{
    g_ok = g_fail = 0;
    Ctx c{win, &be, capDir};
    be.setTestMode(true);
    QTest::qWait(300);
    // maior buraco entre dois giros da linha da interface: se a leitura travasse a janela, apareceria aqui
    QElapsedTimer beat;
    qint64 gap = 0;
    beat.start();
    QTimer pulse;
    QObject::connect(&pulse, &QTimer::timeout, win, [&] { gap = qMax(gap, beat.restart()); });
    pulse.start(5);
    win->setProperty("openFile", QFileInfo(glb).absoluteFilePath());
    auto view = [&] { return c.item("view3d"); };
    check(waitFor([&] { return view() && view()->property("drawn").toBool(); }, 90000), "o modelo aparece");
    if (!view()) { printf("FALHOU\n"); return 1; }
    fprintf(stderr, "  maior pausa da janela ao abrir: %lld ms\n", static_cast<long long>(gap));
    const QVariantList clips = view()->property("clips").toList();
    check(!clips.isEmpty(), QString("%1 movimentos na lista").arg(clips.size()));
    auto clip = [&] { return view()->property("clip").toInt(); };
    auto time = [&] { return view()->property("time").toDouble(); };
    auto playing = [&] { return view()->property("playing").toBool(); };
    auto name = [&] { return clips.value(clip()).toMap()["name"].toString(); };
    auto area = [&] {      // o meio da janela, onde esta o modelo, sem os paineis
        const QImage im = win->grabWindow();
        return im.copy(im.width() * 52 / 100, im.height() / 6, im.width() * 45 / 100, im.height() / 2);
    };
    double a = time();
    gap = 0;
    check(clip() == 0 && playing() && waitFor([&] { return std::abs(time() - a) > 0.2; }, 5000), "o primeiro toca sozinho");
    QTest::qWait(1000);
    fprintf(stderr, "  maior pausa da janela tocando: %lld ms\n", static_cast<long long>(gap));
    c.grab("80-movimentos.png");
    QTest::keyClick(win, Qt::Key_Space);
    check(!playing(), "espaco pausa");
    a = time(); QTest::qWait(200);
    check(time() == a, "pausado, o tempo para");
    if (clips.size() > 1) {
        QTest::keyClick(win, Qt::Key_Right);
        check(clip() == 1, "seta: proximo");
        QTest::keyClick(win, Qt::Key_Left); QTest::keyClick(win, Qt::Key_Left);
        check(clip() == clips.size() - 1, "seta: anterior, dando a volta");
    }
    view()->setProperty("clip", 0);
    c.click(c.item("moveSpeed_2"));
    check(view()->property("speed").toDouble() == 2, "velocidade 2x");
    c.click(c.item("moveSpeed_1"));
    // a barra de tempo muda a imagem: a pele segue o clipe
    QQuickItem *bar = c.item("moveTime");
    view()->setProperty("time", 0.0); QTest::qWait(300);
    const QImage i0 = area();
    c.click(bar);
    check(std::abs(time() - view()->property("duration").toDouble() / 2) < 0.1 * view()->property("duration").toDouble(), "clicar na barra de tempo");
    QStringList want;
    for (const char *k : {"run", "roundhouse", "sword_cut", "sword_draw", "shield_block", "bow_aim", "rifle_shoot", "deadlift", "die"}) for (const QVariant &v : clips) if (v.toMap()["name"] == k) want << k;
    if (want.isEmpty()) want << clips.last().toMap()["name"].toString();
    int shot = 81;
    for (const QString &k : want) {      // pela busca, como o dono faria
        QQuickItem *in = c.item("moveSearch");
        c.click(in);
        QTest::keyClick(win, Qt::Key_A, Qt::ControlModifier); QTest::keyClick(win, Qt::Key_Delete);
        typeText(win, k);
        QQuickItem *hit = nullptr;
        waitFor([&] { QList<QQuickItem *> l; findAll(c.root(), "moveItem", l); hit = nullptr; for (QQuickItem *q : l) if (clips.value(q->property("modelData").toMap()["clip"].toInt()).toMap()["name"] == k) hit = q; return hit != nullptr; }, 3000);
        check(hit, "a busca acha " + k);
        if (!hit) continue;
        if (shot == 81) c.grab("80-busca.png");
        c.click(hit);
        check(name() == k, k + " escolhido");
        view()->setProperty("time", view()->property("duration").toDouble() * 0.45);
        const QString arm = clips.value(clip()).toMap()["weapon"].toString();
        if (!arm.isEmpty()) check(waitFor([&] { const QString s = view()->property("weapon").toString(); return !s.isEmpty() && !s.contains(':'); }, 20000), k + ": arma na mao: " + view()->property("weapon").toString());
        QTest::qWait(400);
        check(area() != i0, k + ": a imagem mudou");
        c.grab(QString("%1-%2.png").arg(shot++).arg(k));
    }
    QTest::keyClick(win, Qt::Key_Space);
    check(playing(), "espaco volta a tocar");
    QTest::keyClick(win, Qt::Key_Escape);
    check(waitFor([&] { return !c.item("viewer3d"); }, 5000), "Esc fecha");
    fprintf(stderr, "== %d verificacoes ok, %d falhas\n", g_ok, g_fail);
    printf("%s\n", g_fail == 0 ? "PASSOU" : "FALHOU");
    return g_fail == 0 ? 0 : 1;
}
