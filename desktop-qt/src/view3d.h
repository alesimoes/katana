// Visualizador 3D do desktop (QML: View3D): mostra um .glb com girar, andar e voar. Desenha com OpenGL por
// QQuickFramebufferObject (parte publica do Qt Quick); a malha vem de glbmodel.cpp, lida fora da linha da interface.
#pragma once
#include <QElapsedTimer>
#include <QHash>
#include <QMatrix4x4>
#include <QQuickFramebufferObject>
#include <QSet>
#include <QTimer>
#include <QVariantList>
#include <QVector3D>
#include <QtQml/qqmlregistration.h>
#include <atomic>
#include <memory>

class GlbModel;

// aviso da linha de desenho para o item: o modelo ja apareceu inteiro
class View3DRelay : public QObject
{
    Q_OBJECT
signals:
    void drawn(const void *model);
};

class View3D : public QQuickFramebufferObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY sourceChanged)        // caminho do .glb ("" = nada)
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY modeChanged)                // orbit (girar), walk (andar) ou fly (voar)
    Q_PROPERTY(bool thumb READ thumb WRITE setThumb NOTIFY sourceChanged)              // miniatura: texturas pequenas, sem mouse nem teclado
    Q_PROPERTY(bool dark READ dark WRITE setDark NOTIFY darkChanged)
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)                  // a janela desenha com OpenGL
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)                        // empty, loading, ready, error
    Q_PROPERTY(QString error READ error NOTIFY statusChanged)
    Q_PROPERTY(bool drawn READ drawn NOTIFY drawnChanged)                              // ja apareceu inteiro na tela, com as texturas
    Q_PROPERTY(int triangles READ triangles NOTIFY statusChanged)
    Q_PROPERTY(QVector3D size READ size NOTIFY statusChanged)                          // metros: largura, altura, comprimento
    Q_PROPERTY(QVector3D eye READ eye NOTIFY cameraChanged)
    Q_PROPERTY(QRectF freeArea MEMBER m_free NOTIFY cameraChanged)                     // parte sem paineis por cima: ao girar, o modelo fica no meio dela (vazia = tudo)
    // animacoes do arquivo; tocam sempre em repeticao
    Q_PROPERTY(QVariantList clips READ clips NOTIFY statusChanged)                     // {name, family, say, weapon, time, number}
    Q_PROPERTY(int clip READ clip WRITE setClip NOTIFY clipChanged)                    // -1 = pose do arquivo
    Q_PROPERTY(bool playing READ playing WRITE setPlaying NOTIFY playingChanged)
    Q_PROPERTY(double speed READ speed WRITE setSpeed NOTIFY speedChanged)
    Q_PROPERTY(double time READ time WRITE setTime NOTIFY timeChanged)                 // segundos
    Q_PROPERTY(double duration READ duration NOTIFY clipChanged)
    Q_PROPERTY(QString weapon READ weapon NOTIFY weaponChanged)                        // arma do clipe, ou por que ela nao aparece
public:
    explicit View3D(QQuickItem *parent = nullptr);
    ~View3D() override;
    Renderer *createRenderer() const override;

    QString source() const { return m_source; }
    void setSource(const QString &s);
    QString mode() const { return m_mode; }
    void setMode(const QString &m);
    bool thumb() const { return m_thumb; }
    void setThumb(bool t);
    bool dark() const { return m_dark; }
    void setDark(bool d) { if (d != m_dark) { m_dark = d; emit darkChanged(); update(); } }
    bool available() const;
    QString status() const { return m_status; }
    QString error() const { return m_error; }
    bool drawn() const { return m_drawn; }
    int triangles() const;
    QVector3D size() const;
    QVector3D eye() const;
    QVariantList clips() const { return m_clips; }
    int clip() const { return m_clip; }
    void setClip(int i);
    bool playing() const { return m_playing; }
    void setPlaying(bool p);
    double speed() const { return m_speed; }
    void setSpeed(double s);
    double time() const;
    void setTime(double t);
    double duration() const;
    QString weapon() const;
    Q_INVOKABLE void frame();      // enquadra o modelo de novo
    Q_INVOKABLE void zoom(qreal steps);

signals:
    void sourceChanged();
    void modeChanged();
    void darkChanged();
    void availableChanged();
    void statusChanged();
    void drawnChanged();
    void cameraChanged();
    void clipChanged();
    void playingChanged();
    void speedChanged();
    void timeChanged();
    void weaponChanged();

protected:
    void componentComplete() override;
    void itemChange(ItemChange c, const ItemChangeData &d) override;
    QSGNode *updatePaintNode(QSGNode *n, UpdatePaintNodeData *d) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void keyReleaseEvent(QKeyEvent *e) override;
    void focusOutEvent(QFocusEvent *e) override;

private:
    friend class View3DRenderer;
    void load();
    void place();                  // poe quem anda no comeco do passeio
    void step();                   // um quadro de movimento
    bool advance(float dt);        // false = parado
    QVector3D forward() const;
    QMatrix4x4 viewProj(float aspect) const;
    void tick();                   // um quadro da animacao
    void runTick();                // liga ou desliga o relogio da animacao
    void loadWeapons();
    void moved() { emit cameraChanged(); update(); }

    QString m_source, m_mode = QStringLiteral("orbit"), m_status = QStringLiteral("empty"), m_error;
    bool m_thumb = false, m_dark = true, m_drawn = false, m_complete = false;
    std::shared_ptr<GlbModel> m_model;
    std::shared_ptr<std::atomic_bool> m_cancel;
    int m_ticket = 0;
    // girar: centro, angulos (graus) e distancia; andar e voar: pes e olhar
    QRectF m_free;
    QVector3D m_center, m_feet;
    float m_az = 35, m_el = 18, m_dist = 5, m_yaw = 0, m_pitch = 0, m_fall = 0;
    bool m_placed = false;
    QSet<int> m_keys;
    bool m_fast = false;
    QPointF m_last;
    QTimer m_timer;
    QElapsedTimer m_clock;
    QVariantList m_clips;
    int m_clip = -1;
    bool m_playing = true;
    double m_speed = 1, m_time = 0;
    QTimer m_animTimer;
    QElapsedTimer m_animClock;
    QHash<QString, std::shared_ptr<GlbModel>> m_weapons;      // por nome de arquivo; nulo = lendo
};
