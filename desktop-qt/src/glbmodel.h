// Leitura de um .glb para o visualizador 3D: tudo numa malha so, ja na posicao do mundo, separada por material.
// Nao depende de placa de video; roda numa linha de execucao propria (view3d.cpp).
#pragma once
#include <QImage>
#include <QString>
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

class GlbModel
{
public:
    // thumb: miniatura (texturas pequenas, sem grade de colisao). Em caso de defeito devolve um modelo com error preenchido
    static std::shared_ptr<GlbModel> load(const QString &path, bool thumb, const std::atomic_bool &cancel);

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

private:
    void buildGrid(const std::vector<quint8> &soft);
    template <class F> void nearby(float x0, float z0, float x1, float z1, F f) const;
    float m_cell = 1;
    int m_nx = 0, m_nz = 0;
    std::vector<quint32> m_start, m_tris;                      // por celula (x, z), os triangulos que passam nela
};
