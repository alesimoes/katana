// katana-desktop (Qt6/QML): aplicativo nativo de conversa com o agente do katana.
// Sem navegador e sem servidor HTTP: o backend sobe `katana agent <modelo>` com QProcess.
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QSurfaceFormat>
#include <QTemporaryDir>
#include <QTimer>
#include <memory>

#include "backend.h"
#include "terminal.h"
#include "selftest.h"

#ifdef Q_OS_WIN
#define EXE ".exe"
#else
#define EXE ""
#endif

static QString pick(const QString &given, const QStringList &cands)
{
    if (!given.isEmpty())
        return given;
    for (const QString &c : cands)
        if (QFileInfo::exists(c))
            return QDir::cleanPath(c);
    return cands.first();
}

int main(int argc, char **argv)
{
    bool selftest = false, standin = false, studio = false;
    for (int i = 1; i < argc; ++i) {
        if (QByteArray(argv[i]) == "--selftest")
            selftest = true;
        if (QByteArray(argv[i]) == "--selftest-standin")
            selftest = standin = true;
        if (QByteArray(argv[i]).startsWith("--selftest-studio"))
            selftest = standin = studio = true;
        if (QByteArray(argv[i]).startsWith("--selftest-viewer"))
            selftest = standin = studio = true;
        if (QByteArray(argv[i]) == "--selftest-anim")      // so texto: sem janela, sem placa, sem motor
            return runAnimTest(i + 1 < argc ? QString::fromLocal8Bit(argv[i + 1]) : QString());
    }
    // teste com motor de mentira: HOME temporario (o ~/.katana do dono nao e tocado) com especializacoes e um modelo de mentira
    QTemporaryDir standinDir;
    if (standin) {
        qputenv("HOME", standinDir.path().toUtf8());
        QDir().mkpath(standinDir.path() + "/.katana/specs");
        QDir().mkpath(standinDir.path() + "/models");
        for (const char *f : {"/.katana/specs/tools.kspec", "/.katana/specs/teacher.kspec", "/.katana/specs/outro-base.kspec",
                              "/models/Qwen4-35B-A3B-standin.gguf"}) {
            QFile x(standinDir.path() + f);
            x.open(QIODevice::WriteOnly);
            x.write("x");
        }
        qunsetenv("KATANA_SPEC");
    }
    if (selftest && qEnvironmentVariableIsEmpty("KATANA_TRUST"))
        qputenv("KATANA_TRUST", "1");  // no teste automatico ninguem responde ao "confiar nesta pasta?"
    if (selftest && !studio && qEnvironmentVariableIsEmpty("QT_QUICK_BACKEND"))
        qputenv("QT_QUICK_BACKEND", "software");  // captura sem GPU (modo offscreen)

    // o visualizador 3D (view3d.cpp) desenha com OpenGL: a janela toda usa o mesmo, tambem no Windows
    if (qEnvironmentVariable("QT_QUICK_BACKEND") != "software") {
        QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
        QSurfaceFormat f = QSurfaceFormat::defaultFormat();
        f.setVersion(3, 3);
        f.setProfile(QSurfaceFormat::CoreProfile);
        f.setDepthBufferSize(24);
        f.setStencilBufferSize(8);
        QSurfaceFormat::setDefaultFormat(f);
    }

    QGuiApplication app(argc, argv);
    app.setApplicationName("katana-desktop");
    app.setApplicationDisplayName("Katana");
    app.setOrganizationName("katana");
    QGuiApplication::setDesktopFileName("katana-desktop");  // casa com katana-desktop.desktop (dock)
    {   // fonte embutida (JetBrains Mono, licenca OFL em fonts/): interface e codigo
        for (const char *f : {"JetBrainsMono-Regular", "JetBrainsMono-Medium", "JetBrainsMono-SemiBold", "JetBrainsMono-Bold",
                              "JetBrainsMono-Italic", "IBMPlexSans-Regular", "IBMPlexSans-Medium", "IBMPlexSans-SemiBold", "IBMPlexSans-Bold", "IBMPlexSans-Italic", "IBMPlexMono-Regular", "IBMPlexMono-Medium"})
            QFontDatabase::addApplicationFont(QString(":/fonts/%1.ttf").arg(f));
    }
    {
        QIcon ic;
        for (int t : {16, 32, 48, 64, 128, 256, 512})
            ic.addFile(QString(":/icons/katana-%1.png").arg(t), QSize(t, t));
        QGuiApplication::setWindowIcon(ic);
    }
    QQuickStyle::setStyle("Basic");

    QCommandLineParser cli;
    cli.setApplicationDescription("Janela de conversa com o agente do katana");
    cli.addHelpOption();
    QCommandLineOption oKatana("katana", "Caminho do executavel katana.", "caminho");
    QCommandLineOption oModels("models", "Pasta dos modelos (.gguf).", "pasta");
    QCommandLineOption oSelf("selftest", "Teste automatico (usa o modelo pequeno e grava capturas).");
    QCommandLineOption oCap("capturas", "Pasta das capturas do selftest.", "pasta");
    QCommandLineOption oStandin("selftest-standin", "Teste automatico com motor de mentira (--katana tools/standin-engine.sh), sem modelo.");
    QCommandLineOption oModel("selftest-model", "Modelo do selftest.", "arquivo", "Qwen3.6-35B-A3B-UD-Q4_K_M.gguf");
    QCommandLineOption oStudio("selftest-studio", "Teste das previas do estudio e do visualizador 3D, com motor de mentira e os arquivos desta pasta (precisa de OpenGL: Xvfb serve).", "pasta");
    QCommandLineOption oEngine("selftest-engine", "katana de verdade para o teste de exportar para FiveM.", "caminho");
    QCommandLineOption oOpen("selftest-open", "Abre a janela com o motor de verdade, espera ele responder, grava a captura e sai (0 = tudo certo).", "arquivo.png");
    QCommandLineOption oView("view", "Abre um arquivo .glb no visualizador 3D (o arquivo solto na janela tambem abre).", "arquivo.glb");
    QCommandLineOption oViewer("selftest-viewer", "Teste dos movimentos no visualizador 3D com este arquivo, com motor de mentira (precisa de OpenGL: Xvfb serve).", "arquivo.glb");
    QCommandLineOption oAnim("selftest-anim", "Teste em texto da leitura de animacoes, sem janela; com um arquivo, lista os movimentos dele.");
    cli.addOptions({oViewer, oAnim, oView, oOpen, oKatana, oModels, oSelf, oStandin, oCap, oModel, oStudio, oEngine});
    cli.process(app);

    const QString exe = QCoreApplication::applicationDirPath();
    const QString cwd = QDir::currentPath();
    const QString katana = pick(cli.value(oKatana),
                                {exe + "/katana" EXE, exe + "/../katana" EXE, exe + "/../../katana" EXE, exe + "/../../../katana" EXE,
                                 cwd + "/katana" EXE, cwd + "/../katana" EXE});
    const QString models = standin ? standinDir.path() + "/models" : pick(cli.value(oModels),
                                {exe + "/models", exe + "/../models", exe + "/../../models", exe + "/../../../models",
                                 cwd + "/models", cwd + "/../models",
                                 exe + "/modelos", exe + "/../modelos", exe + "/../../modelos", exe + "/../../../modelos",   // nome antigo
                                 cwd + "/modelos", cwd + "/../modelos"});
    // aplicativo instalado (sem pasta de modelos ao lado): os modelos ficam em KATANA_MODELS ou ~/.katana/models
    QString modelsDir = models;
    if (!QFileInfo::exists(modelsDir)) {
        modelsDir = qEnvironmentVariable("KATANA_MODELS");
        if (modelsDir.isEmpty()) modelsDir = Backend::setupValue("models");      // pasta escolhida na instalacao (katana setup)
        if (!QFileInfo(modelsDir).isDir() && qEnvironmentVariableIsEmpty("KATANA_MODELS")) modelsDir.clear();
        if (modelsDir.isEmpty()) modelsDir = QDir::homePath() + "/.katana/models";
        QDir().mkpath(modelsDir);
    }
    if (!QFileInfo::exists(katana)) {
        fprintf(stderr, "katana nao encontrado; use --katana CAMINHO\n");
        return 1;
    }

    // pasta de dados: KATANA_DESKTOP_HOME ou ~/.katana/desktop
    QTemporaryDir tmp;
    QString home = qEnvironmentVariable("KATANA_DESKTOP_HOME");
    if (home.isEmpty()) {
        if (selftest) {
            home = tmp.path();  // o selftest nunca toca no ~/.katana do dono
        } else {
            home = QDir::homePath() + "/.katana/desktop";
        }
    }
    QDir().mkpath(home);

    Backend backend(katana, modelsDir, home);
    // o terminal nasce antes do engine: no fim o engine morre primeiro e as ligacoes QML nao leem um ponteiro nulo
    Terminal terminal(home);
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("terminal", &terminal);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(2); },
                     Qt::QueuedConnection);
    engine.loadFromModule("Katana", "Main");
    if (engine.rootObjects().isEmpty())
        return 2;
    auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &backend, &Backend::shutdown);
    // --view ARQUIVO, ou o .glb como unico argumento (abrir com)
    QString view = cli.value(oView);
    if (view.isEmpty() && !cli.positionalArguments().isEmpty()) view = cli.positionalArguments().first();
    if (QFileInfo(view).isFile() && view.endsWith(".glb", Qt::CaseInsensitive))
        win->setProperty("openFile", QFileInfo(view).absoluteFilePath());

    fprintf(stderr, "katana-desktop | katana: %s | models: %s | dados: %s\n", qPrintable(katana), qPrintable(modelsDir),
            qPrintable(home));

    if (selftest) {
        QString cap = cli.value(oCap);
        QTimer::singleShot(0, &app, [&] {
            int rc = cli.isSet(oViewer) ? runViewerTest(backend, win, cap, cli.value(oViewer)) : studio ? runStudioTest(backend, win, cap, cli.value(oStudio), cli.value(oEngine)) : standin ? runStandinTest(backend, win, cap) : runSelfTest(backend, win, cap, cli.value(oModel));
            backend.shutdown();
            QCoreApplication::exit(rc);
        });
    } else if (cli.isSet(oOpen)) {      // conferencia do pacote instalado: a janela desenha e o motor responde version, hw e catalog
        auto *t = new QTimer(&app);
        auto left = std::make_shared<int>(60);
        QObject::connect(t, &QTimer::timeout, &app, [&, t, left] {
            const bool up = !backend.machine().isEmpty() && !backend.catalog().isEmpty() && !backend.engineVersion().startsWith("versao do motor");
            if (!up && --*left > 0) return;
            t->stop();
            QTimer::singleShot(1500, &app, [&, up] {
                const QImage im = win->grabWindow();
                const bool drawn = !im.isNull() && im.save(cli.value(oOpen));
                fprintf(stderr, "selftest-open: engine %s, window %s\n", up ? "ok" : "FAILED", drawn ? "ok" : "FAILED");
                backend.shutdown();
                QCoreApplication::exit(up && drawn ? 0 : 3);
            });
        });
        t->start(500);
    } else {
        QTimer::singleShot(0, &backend, &Backend::autoStartDefault);
    }
    return app.exec();
}
