// Leitura de um .glb para o visualizador 3D: tudo numa malha so, ja na posicao do mundo, separada por material.
// Nao depende de placa de video; roda numa linha de execucao propria (view3d.cpp).
#pragma once
#include <QImage>
#include <QMatrix4x4>
#include <QString>
#include <QStringList>
#include <QVector3D>
#include <atomic>
#include <memory>
#include <vector>

struct GlbVertex {
    float p[3], n[3], uv[2];
    quint8 c[4];
};

struct GlbMaterial {
    float base[4] = {1, 1, 1, 1}, emissive[3] = {0, 0, 0};
    float metal = 1, rough = 1, normalScale = 1, occlusion = 1, coat = 0, coatRough = 0, cut = 0.5f;
    int alpha = 0;                                             // 0 opaco, 1 recorte, 2 transparente
    bool twoSided = false, unlit = false, soft = false;        // soft: folhagem, nao segura quem anda
    int tBase = -1, tMr = -1, tNormal = -1, tEmissive = -1, tOcclusion = -1;   // posicao em images
};

struct GlbGroup {
    int material;
    quint32 first, count;
};

struct GlbImage {
    QImage im;
    bool srgb = false;
};

// vertice de um modelo com animacoes: posicao de repouso e ate 4 ossos (posicoes em GlbModel::bones)
struct GlbSkinVertex {
    float p[3], n[3];
    quint16 j[4], w[4];
};

struct GlbNode {
    int parent = -1;
    bool fixed = false;                                        // veio com matriz pronta (m)
    float t[3] = {0, 0, 0}, r[4] = {0, 0, 0, 1}, s[3] = {1, 1, 1};
    QMatrix4x4 m, rest;                                        // matriz do arquivo; posicao no mundo sem animacao
    QString name;
};

struct GlbTrack {
    int node, path, interp;                                    // path: 0 lugar, 1 giro, 2 tamanho; interp: 0 LINEAR, 1 STEP, 2 CUBICSPLINE
    quint32 count, times, values;                              // posicoes em GlbModel::keys
};

struct GlbClip {
    QString name, family, say, weapon, style;                  // family: comeco do nome que se repete em outros clipes
    float time = 0, event = -1, ammo[2] = {0, -1};
    bool loop = true;
    std::vector<float> draw;                                   // corda do arco ao longo do clipe
    int number = 0;                                            // posicao em ordem alfabetica, a partir de 1
    quint32 first = 0, count = 0;                              // em GlbModel::tracks
};

struct GlbArm {                                                // extras.life.weapons: onde cada arma fica
    QString name, label, draw, sheathe, thrown, ammo, with;
    QStringList own;
    int hand = -1, back = -1;
    float at[7], holster[7], nock[2][7];                       // lugar e giro no osso; flecha com a corda solta e puxada
    bool hasNock = false;
};

struct GlbHeld {
    QString file;                                              // weapons/<file>.glb
    QMatrix4x4 at;
    float draw = 0;
};

class GlbModel
{
public:
    // Thumb: miniatura (texturas pequenas, sem colisao nem animacoes); Part: arma na mao. Em caso de defeito devolve um modelo com error preenchido
    enum Use { Whole, Thumb, Part };
    static std::shared_ptr<GlbModel> load(const QString &path, Use use, const std::atomic_bool &cancel);

    QString error, kind;                                       // kind: extras.world.kind ou "vehicle" (vazio = nao diz)
    std::vector<GlbVertex> v;
    std::vector<quint32> idx;
    std::vector<GlbGroup> groups;
    std::vector<GlbMaterial> materials;
    std::vector<GlbImage> images;
    QVector3D lo, hi, spawn;
    bool hasSpawn = false;
    int front = 1;                                             // para que lado o modelo olha: 1 = +Z, -1 = -Z (veiculos do estudio)

    // andar: altura do piso mais alto que nao passa de fromY; empurra uma esfera para fora das paredes
    bool floorAt(float x, float z, float fromY, float *y) const;
    bool openSky(float x, float z, float y) const;             // nada acima deste ponto
    QVector3D pushOut(QVector3D c, float radius) const;

    // animacoes: tudo vazio quando o arquivo nao tem nenhuma
    std::vector<GlbSkinVertex> skin;                           // um para cada v
    std::vector<std::pair<int, QMatrix4x4>> bones;             // no e matriz de repouso; o primeiro e sempre a identidade
    std::vector<GlbNode> nodes;
    std::vector<GlbClip> clips;
    std::vector<GlbArm> arms;
    std::vector<float> morph;                                  // so em Part: primeira forma do arquivo, 6 numeros por vertice
    void pose(int clip, float t, std::vector<QMatrix4x4> *world) const;      // posicao de cada no no mundo em t; clip < 0 = repouso
    std::vector<GlbHeld> held(int clip, float t, const std::vector<QMatrix4x4> &world) const;
    QStringList weaponFiles(int clip) const;                   // tudo que held pode pedir neste clipe

private:
    void readClips(const struct Reader &r);
    std::vector<const GlbArm *> armsOf(const GlbClip &c) const;
    std::vector<GlbTrack> tracks;
    std::vector<float> keys;
    std::vector<int> m_live;                                   // nos que alguma animacao mexe, pai antes do filho
    void buildGrid(const std::vector<quint8> &soft);
    template <class F> void nearby(float x0, float z0, float x1, float z1, F f) const;
    float m_cell = 1;
    int m_nx = 0, m_nz = 0;
    std::vector<quint32> m_start, m_tris;                      // por celula (x, z), os triangulos que passam nela
};
