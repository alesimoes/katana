#pragma once
#include <QString>

class Backend;
class QQuickWindow;

// Teste de ponta a ponta com o modelo pequeno; devolve 0 se tudo passou
// Teste com motor de mentira (sem modelo): marcadores NOTIFY/FILE/FINDING, "parou sem responder" e especializacoes
int runStudioTest(Backend &be, QQuickWindow *win, const QString &capDir, const QString &samples, const QString &engine);
// movimentos de um .glb: leitura e contas em texto (glb vazio = so o exemplo montado no teste), e o visualizador na janela
int runAnimTest(const QString &glb);
int runViewerTest(Backend &be, QQuickWindow *win, const QString &capDir, const QString &glb);
int runStandinTest(Backend &backend, QQuickWindow *win, const QString &capDir);
int runSelfTest(Backend &backend, QQuickWindow *win, const QString &capDir, const QString &model);
