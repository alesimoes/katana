#include "view3d.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <QOpenGLFramebufferObject>
#include <QOpenGLShaderProgram>
#include <QPointer>
#include <QQuickOpenGLUtils>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QThreadPool>
#include <QtMath>
#include <algorithm>
#include <map>

#include "glbmodel.h"

static const float kEye = 1.68f, kBody = 0.28f, kStep = 0.55f, kLens = 15;      // altura dos olhos, raio de quem anda, degrau que sobe; meia abertura da lente ao girar (graus): estreita, para nada perto da camera parecer maior

// ---------- desenho (linha de execucao do Qt Quick) ----------

static const char *VS = R"(
in vec3 aP; in vec3 aN; in vec2 aT; in vec4 aC;
in vec4 aJ; in vec4 aW; in vec3 aMP; in vec3 aMN;      // ossos e pesos; forma (corda do arco)
uniform mat4 uVP; uniform vec3 uEye; uniform mat4 uModel; uniform float uMorph; uniform float uSkin;
uniform highp sampler2D tPose;      // 3 pontos por osso: as linhas da matriz
out vec3 vP; out vec3 vN; out vec2 vT; out vec4 vC;
void bone(float j, float w, inout vec4 a, inout vec4 b, inout vec4 c) {
    if (w <= 0.0) return;
    int i = int(j + 0.5); ivec2 q = ivec2((i % 512) * 3, i / 512);
    a += texelFetch(tPose, q, 0) * w; b += texelFetch(tPose, q + ivec2(1, 0), 0) * w; c += texelFetch(tPose, q + ivec2(2, 0), 0) * w;
}
void main() {
    vec4 p = vec4(aP, 1.0); vec3 n = aN;
    if (uMorph > 0.0) { p.xyz += aMP * uMorph; n += aMN * uMorph; }
    if (uSkin > 0.5) {
        vec4 a = vec4(0.0), b = vec4(0.0), c = vec4(0.0);
        bone(aJ.x, aW.x, a, b, c); bone(aJ.y, aW.y, a, b, c); bone(aJ.z, aW.z, a, b, c); bone(aJ.w, aW.w, a, b, c);
        p = vec4(vec3(dot(a, p), dot(b, p), dot(c, p)) / max(dot(aW, vec4(1.0)), 1e-4), 1.0);
        vec3 k = cross(b.xyz, c.xyz);      // cofatores: certo tambem com tamanho diferente por eixo
        n = vec3(dot(k, n), dot(cross(c.xyz, a.xyz), n), dot(cross(a.xyz, b.xyz), n)) * (dot(a.xyz, k) < 0.0 ? -1.0 : 1.0);
        n = dot(n, n) > 0.0 ? normalize(n) : aN;
    }
    vP = (uModel * p).xyz - uEye; vN = mat3(uModel) * n; vT = aT; vC = aC; gl_Position = uVP * vec4(vP, 1.0);
}
)";

static const char *FS_LIGHT = R"(
const float PI = 3.14159265;
uniform float uDark;
const vec3 SUN = vec3(0.45, 0.72, 0.53);
// ceu simples: serve de luz ambiente e de reflexo, sem arquivo de ambiente
vec3 sky(vec3 d, float rough) {
    float w = mix(0.06, 0.9, rough);
    vec3 up = mix(vec3(0.62, 0.68, 0.76), vec3(0.34, 0.46, 0.70), clamp(d.y, 0.0, 1.0));
    vec3 lo = vec3(0.20, 0.185, 0.17);
    vec3 c = mix(lo, up, smoothstep(-w, w, d.y));
    float s = max(dot(d, normalize(vec3(-0.75, 0.42, -0.5))), 0.0);      // janela de luz atras, para o contorno
    return c + vec3(0.55, 0.60, 0.68) * pow(s, mix(24.0, 2.0, rough)) * mix(1.4, 0.25, rough);
}
vec3 tone(vec3 c) {
    c *= 0.74;      // exposicao baixa: com 0.92 a pele clara lavava e parecia brilhar
    c = clamp((c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14), 0.0, 1.0);
    return mix(c * 12.92, 1.055 * pow(max(c, vec3(1e-5)), vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
}
)";

static const char *FS = R"(
in vec3 vP; in vec3 vN; in vec2 vT; in vec4 vC;
out vec4 oC;
uniform sampler2D tBase, tMr, tNormal, tEmissive, tOcclusion;
uniform vec4 uBase; uniform vec3 uEmissive;
uniform vec4 uPbr;       // metal, aspereza, forca do relevo, oclusao
uniform vec4 uCoat;      // verniz, aspereza do verniz, corte, tipo de transparencia
uniform vec4 uHas;       // relevo, sem luz, -, -
vec3 lit(vec3 n, vec3 v, vec3 l, vec3 col, vec3 alb, vec3 f0, float r) {
    float nl = max(dot(n, l), 0.0); if (nl <= 0.0) return vec3(0.0);
    vec3 h = normalize(l + v);
    float nv = max(dot(n, v), 1e-3), nh = max(dot(n, h), 0.0), vh = max(dot(v, h), 0.0), a = max(r * r, 0.002), a2 = a * a;
    float d = nh * nh * (a2 - 1.0) + 1.0, D = a2 / (PI * d * d), k = (r + 1.0) * (r + 1.0) / 8.0;
    float G = 1.0 / ((nl * (1.0 - k) + k) * (nv * (1.0 - k) + k) * 4.0);
    vec3 F = f0 + (1.0 - f0) * pow(1.0 - vh, 5.0);
    return (alb * (1.0 - F) / PI + F * min(D * G, 60.0)) * col * nl;
}
vec3 envSpec(vec3 f0, float r, float nv) {
    vec4 q = r * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04);
    float a = min(q.x * q.x, exp2(-9.28 * nv)) * q.x + q.y;
    vec2 ab = vec2(-1.04, 1.04) * a + q.zw;
    return f0 * ab.x + ab.y;
}
void main() {
    vec4 b = texture(tBase, vT) * uBase * vC;
    if (uCoat.w == 1.0 && b.a < uCoat.z) discard;
    if (uHas.y > 0.5) { oC = vec4(tone(b.rgb), uCoat.w == 2.0 ? b.a : 1.0); oC.rgb *= oC.a; return; }
    vec3 v = normalize(-vP), dx = dFdx(vP), dy = dFdy(vP), face = normalize(cross(dx, dy));
    vec3 g = dot(vN, vN) > 0.01 ? normalize(vN) : face;
    if (dot(face, v) < 0.0) face = -face;
    if (dot(g, face) < 0.0) g = -g;
    vec3 n = g;
    if (uHas.x > 0.5) {      // relevo sem tangentes no arquivo: a base sai das derivadas
        vec2 tx = dFdx(vT), ty = dFdy(vT);
        vec3 px = cross(dy, g), py = cross(g, dx), T = px * tx.x + py * ty.x, B = px * tx.y + py * ty.y;
        float m = max(dot(T, T), dot(B, B));
        if (m > 0.0) { vec3 t = texture(tNormal, vT).xyz * 2.0 - 1.0; t.xy *= uPbr.z; float s = inversesqrt(m); n = normalize(T * s * t.x - B * s * t.y + g * max(t.z, 0.05)); }
    }
    vec4 mr = texture(tMr, vT);
    float metal = clamp(mr.b * uPbr.x, 0.0, 1.0), rough = clamp(mr.g * uPbr.y, 0.045, 1.0), occ = 1.0 + uPbr.w * (texture(tOcclusion, vT).r - 1.0);
    vec3 alb = b.rgb * (1.0 - metal), f0 = mix(vec3(0.04), b.rgb, metal);
    float nv = max(dot(n, v), 1e-3);
    vec3 r = reflect(-v, n), sun = normalize(SUN);
    vec3 spec = lit(n, v, sun, vec3(2.9, 2.75, 2.5), vec3(0.0), f0, rough) + sky(r, rough) * envSpec(f0, rough, nv) * occ;
    vec3 c = lit(n, v, sun, vec3(2.9, 2.75, 2.5), alb, f0, rough) - lit(n, v, sun, vec3(2.9, 2.75, 2.5), vec3(0.0), f0, rough)
           + alb * sky(n, 1.0) * occ;
    c += spec;
    if (uCoat.x > 0.0) {
        float cr = clamp(uCoat.y, 0.045, 1.0), f = uCoat.x * (0.04 + 0.96 * pow(1.0 - max(dot(g, v), 0.0), 5.0));
        vec3 coat = lit(g, v, sun, vec3(2.9, 2.75, 2.5), vec3(0.0), vec3(0.04), cr) * uCoat.x + sky(reflect(-v, g), cr) * f;
        c = c * (1.0 - f) + coat; spec += coat;
    }
    c += texture(tEmissive, vT).rgb * uEmissive;
    float a = 1.0;
    if (uCoat.w == 2.0) { a = b.a; a = clamp(a + max(spec.r, max(spec.g, spec.b)) * (1.0 - a), 0.0, 1.0); }      // reflexo aparece mesmo no vidro claro
    oC = vec4(tone(c) * a, a);
}
)";

static const char *VS_FULL = R"(
in vec2 aP; out vec2 vS;
void main() { vS = aP; gl_Position = vec4(aP, 0.0, 1.0); }
)";

// fundo e chao: um raio por ponto da tela; o chao tem malha de 1 m e some com a distancia
static const char *FS_BACK = R"(
in vec2 vS; out vec4 oC;
uniform mat4 uInv, uVP; uniform vec3 uEye; uniform float uFloor, uReach, uGround;
void main() {
    vec4 q = uInv * vec4(vS, 1.0, 1.0); vec3 d = normalize(q.xyz / q.w);
    vec3 top = mix(vec3(0.80, 0.83, 0.88), vec3(0.115, 0.11, 0.135), uDark), low = mix(vec3(0.95, 0.95, 0.96), vec3(0.20, 0.19, 0.225), uDark);
    vec3 c = mix(low, top, smoothstep(-0.15, 0.6, d.y));
    gl_FragDepth = 1.0;
    if (uGround > 0.5) {
        float t = (uFloor - uEye.y) / d.y;
        if (t > 0.0) {
            vec3 p = d * t; vec2 w = p.xz + uEye.xz, f = fwidth(w) * 1.2, g = abs(fract(w - 0.5) - 0.5), h = abs(fract(w / 10.0 - 0.5) - 0.5) * 10.0;
            vec2 l1 = 1.0 - smoothstep(vec2(0.0), f, g), l2 = 1.0 - smoothstep(vec2(0.0), f * 1.4, h);
            float line = max(max(l1.x, l1.y) * 0.35 * clamp(1.0 - max(f.x, f.y) * 2.0, 0.0, 1.0), max(l2.x, l2.y) * 0.6);
            float fade = 1.0 - smoothstep(uReach * 0.35, uReach, length(p));
            vec3 floorC = mix(vec3(0.86, 0.86, 0.88), vec3(0.155, 0.15, 0.175), uDark), lineC = mix(vec3(0.66, 0.66, 0.72), vec3(0.32, 0.30, 0.37), uDark);
            c = mix(c, mix(floorC, lineC, line), fade);
            vec4 k = uVP * vec4(p, 1.0);
            if (fade > 0.02) gl_FragDepth = clamp(k.z / k.w * 0.5 + 0.5, 0.0, 1.0);
        }
    }
    oC = vec4(c, 1.0);
}
)";

class View3DRenderer : public QQuickFramebufferObject::Renderer, protected QOpenGLExtraFunctions
{
public:
    ~View3DRenderer() override { drop(); }

    QOpenGLFramebufferObject *createFramebufferObject(const QSize &size) override
    {
        QOpenGLFramebufferObjectFormat f;
        f.setAttachment(QOpenGLFramebufferObject::CombinedDepthStencil);
        f.setSamples(4);
        return new QOpenGLFramebufferObject(size, f);
    }

    void synchronize(QQuickFramebufferObject *item) override
    {
        auto *v = static_cast<View3D *>(item);
        if (v->m_model != m_model) { m_model = v->m_model; m_fresh = true; m_done = false; }
        m_clip = v->m_clip; m_time = float(v->time());
        m_weapons = v->m_weapons;
        const float aspect = v->height() > 0 ? float(v->width() / v->height()) : 1.f;
        m_vp = v->viewProj(aspect);
        m_eye = v->eye();
        m_dark = v->m_dark;
        if (!m_relay) {      // a ligacao some com o item; o aviso sai da linha de desenho
            m_relay = std::make_unique<View3DRelay>();
            QObject::connect(m_relay.get(), &View3DRelay::drawn, v, [v](const void *m) { if (v->m_model.get() == m && !v->m_drawn) { v->m_drawn = true; emit v->drawnChanged(); } }, Qt::QueuedConnection);
        }
    }

    void render() override
    {
        if (!m_ready) init();
        if (m_fresh) { dropModel(); m_fresh = false; upload(m_main, m_model); }
        glDisable(GL_SCISSOR_TEST);
        glViewport(0, 0, framebufferObject()->width(), framebufferObject()->height());
        glClearColor(0, 0, 0, 0);
        glDepthMask(GL_TRUE);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        if (m_ok && m_model && m_main.vao) {
            pose();
            bool more = textures(m_main);
            for (const GlbHeld &h : m_held) if (auto it = m_parts.find(h.file); it != m_parts.end()) more = textures(it->second) || more;
            draw();
            if (more) update();
            else if (!m_done) { m_done = true; emit m_relay->drawn(m_model.get()); }
        }
        QQuickOpenGLUtils::resetOpenGLState();
    }

private:
    void init()
    {
        m_ready = true;
        initializeOpenGLFunctions();
        QOpenGLContext *c = QOpenGLContext::currentContext();
        const bool es = c->isOpenGLES();
        const QByteArray head = es ? "#version 300 es\nprecision highp float;\nprecision highp int;\n" : "#version 330\n";
        auto make = [&](QOpenGLShaderProgram &p, const char *vs, const QByteArray &fs) {
            p.addShaderFromSourceCode(QOpenGLShader::Vertex, head + vs);
            p.addShaderFromSourceCode(QOpenGLShader::Fragment, head + fs);
            p.bindAttributeLocation("aP", 0); p.bindAttributeLocation("aN", 1); p.bindAttributeLocation("aT", 2); p.bindAttributeLocation("aC", 3);
            p.bindAttributeLocation("aJ", 4); p.bindAttributeLocation("aW", 5); p.bindAttributeLocation("aMP", 6); p.bindAttributeLocation("aMN", 7);
            if (p.link()) return true;
            qWarning("view3d: %s", qPrintable(p.log()));
            return false;
        };
        m_ok = make(m_prog, VS, QByteArray(FS_LIGHT) + FS) && make(m_back, VS_FULL, QByteArray(FS_LIGHT) + FS_BACK);
        if (!m_ok) return;
        const quint8 w[4] = {255, 255, 255, 255};
        glGenTextures(1, &m_white);
        glBindTexture(GL_TEXTURE_2D, m_white);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, w);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        static const float tri[] = {-1, -1, 3, -1, -1, 3};
        glGenVertexArrays(1, &m_fullVao); glGenBuffers(1, &m_fullBuf);
        glBindVertexArray(m_fullVao);
        glBindBuffer(GL_ARRAY_BUFFER, m_fullBuf);
        glBufferData(GL_ARRAY_BUFFER, sizeof tri, tri, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        glBindVertexArray(0);
        if (c->hasExtension("GL_EXT_texture_filter_anisotropic")) glGetFloatv(0x84FF, &m_aniso);
    }

    struct Mesh {      // um modelo na placa: o principal ou uma arma
        std::shared_ptr<GlbModel> model;
        GLuint vao = 0, buf[3] = {0, 0, 0};
        std::vector<GLuint> tex;
        size_t next = 0;
    };

    void upload(Mesh &g, const std::shared_ptr<GlbModel> &model)
    {
        if (!m_ok || !model || model->idx.empty()) return;
        g.model = model;
        glGenVertexArrays(1, &g.vao); glGenBuffers(3, g.buf);
        glBindVertexArray(g.vao);
        glBindBuffer(GL_ARRAY_BUFFER, g.buf[0]);
        glBufferData(GL_ARRAY_BUFFER, qsizetype(model->v.size() * sizeof(GlbVertex)), model->v.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.buf[1]);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, qsizetype(model->idx.size() * 4), model->idx.data(), GL_STATIC_DRAW);
        auto at = [&](GLuint i, int n, GLenum t, bool norm, size_t off) { glEnableVertexAttribArray(i); glVertexAttribPointer(i, n, t, norm, sizeof(GlbVertex), reinterpret_cast<const void *>(off)); };
        at(0, 3, GL_FLOAT, false, offsetof(GlbVertex, p)); at(1, 3, GL_FLOAT, false, offsetof(GlbVertex, n));
        at(2, 2, GL_FLOAT, false, offsetof(GlbVertex, uv)); at(3, 4, GL_UNSIGNED_BYTE, true, offsetof(GlbVertex, c));
        const bool rig = !model->skin.empty(), morph = model->morph.size() == model->v.size() * 6;
        if (rig || morph) {
            glBindBuffer(GL_ARRAY_BUFFER, g.buf[2]);
            if (rig) glBufferData(GL_ARRAY_BUFFER, qsizetype(model->skin.size() * sizeof(GlbSkinVertex)), model->skin.data(), GL_STATIC_DRAW);
            else glBufferData(GL_ARRAY_BUFFER, qsizetype(model->morph.size() * sizeof(float)), model->morph.data(), GL_STATIC_DRAW);
            auto more = [&](GLuint i, int n, GLenum t, bool norm, int stride, size_t off) { glEnableVertexAttribArray(i); glVertexAttribPointer(i, n, t, norm, stride, reinterpret_cast<const void *>(off)); };
            if (rig) {      // no lugar da posicao parada, a de repouso
                const int s = sizeof(GlbSkinVertex);
                more(0, 3, GL_FLOAT, false, s, offsetof(GlbSkinVertex, p)); more(1, 3, GL_FLOAT, false, s, offsetof(GlbSkinVertex, n));
                more(4, 4, GL_UNSIGNED_SHORT, false, s, offsetof(GlbSkinVertex, j)); more(5, 4, GL_UNSIGNED_SHORT, true, s, offsetof(GlbSkinVertex, w));
            } else { more(6, 3, GL_FLOAT, false, 24, 0); more(7, 3, GL_FLOAT, false, 24, 12); }
        }
        glBindVertexArray(0);
        g.tex.assign(model->images.size(), 0);
        g.next = 0;
    }

    void pose()      // ossos do instante e armas na mao; a pele fica por conta da placa
    {
        m_held.clear();
        if (m_model->skin.empty()) return;
        m_model->pose(m_clip, m_time, &m_world);
        const size_t n = m_model->bones.size(), rows = (n + 511) / 512;
        m_bones.assign(rows * 512 * 12, 0.f);
        for (size_t i = 0; i < n; i++) {
            const auto &[node, inv] = m_model->bones[i];
            const QMatrix4x4 m = node < 0 ? inv : m_world[size_t(node)] * inv;
            for (int r = 0; r < 3; r++) for (int c = 0; c < 4; c++) m_bones[i * 12 + size_t(r * 4 + c)] = m(r, c);
        }
        glActiveTexture(GL_TEXTURE5);
        if (!m_poseTex) {
            glGenTextures(1, &m_poseTex);
            glBindTexture(GL_TEXTURE_2D, m_poseTex);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            m_poseRows = 0;
        }
        glBindTexture(GL_TEXTURE_2D, m_poseTex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        if (m_poseRows != rows) glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 1536, GLsizei(rows), 0, GL_RGBA, GL_FLOAT, m_bones.data());
        else glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 1536, GLsizei(rows), GL_RGBA, GL_FLOAT, m_bones.data());
        m_poseRows = rows;
        for (const GlbHeld &h : m_model->held(m_clip, m_time, m_world)) {
            const auto w = m_weapons.constFind(h.file);
            if (w == m_weapons.constEnd() || !*w || (*w)->idx.empty()) continue;
            Mesh &g = m_parts[h.file];
            if (!g.vao) upload(g, *w);
            if (g.vao) m_held.push_back(h);
        }
    }

    bool textures(Mesh &m)      // poucas por quadro, para a janela nao travar; true = ainda falta
    {
        qint64 left = 12 * 1048576;
        for (; m.next < m.tex.size() && left > 0; m.next++) {
            const GlbImage &g = m.model->images[m.next];
            if (g.im.isNull()) continue;
            glActiveTexture(GL_TEXTURE0);
            glGenTextures(1, &m.tex[m.next]);
            glBindTexture(GL_TEXTURE_2D, m.tex[m.next]);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
            glTexImage2D(GL_TEXTURE_2D, 0, g.srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8, g.im.width(), g.im.height(), 0, GL_RGBA, GL_UNSIGNED_BYTE, g.im.constBits());
            glGenerateMipmap(GL_TEXTURE_2D);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
            if (m_aniso > 1) glTexParameterf(GL_TEXTURE_2D, 0x84FE, qMin(m_aniso, 8.f));
            left -= g.im.sizeInBytes();
        }
        return m.next < m.tex.size();
    }

    void draw()
    {
        glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL);
        glDisable(GL_BLEND); glDisable(GL_STENCIL_TEST); glFrontFace(GL_CCW);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        const float reach = qMax(12.f, (m_model->hi - m_model->lo).length() * 2.5f);

        glDisable(GL_CULL_FACE);
        m_back.bind();
        m_back.setUniformValue("uInv", m_vp.inverted());
        m_back.setUniformValue("uVP", m_vp);
        m_back.setUniformValue("uEye", m_eye);
        m_back.setUniformValue("uFloor", m_model->lo.y() - 0.004f);
        m_back.setUniformValue("uReach", reach);
        m_back.setUniformValue("uGround", 1.f);
        m_back.setUniformValue("uDark", m_dark ? 1.f : 0.f);
        glBindVertexArray(m_fullVao);
        glDrawArrays(GL_TRIANGLES, 0, 3);

        m_prog.bind();
        m_prog.setUniformValue("uVP", m_vp);
        m_prog.setUniformValue("uEye", m_eye);
        static const char *const S[] = {"tBase", "tMr", "tNormal", "tEmissive", "tOcclusion"};
        for (int i = 0; i < 5; i++) m_prog.setUniformValue(S[i], i);
        m_prog.setUniformValue("tPose", 5);
        glActiveTexture(GL_TEXTURE5); glBindTexture(GL_TEXTURE_2D, m_model->skin.empty() ? m_white : m_poseTex);
        for (int pass = 0; pass < 2; pass++) {      // transparentes por ultimo, sem gravar profundidade
            if (pass) { glEnable(GL_BLEND); glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA); glDepthMask(GL_FALSE); }
            draw(m_main, QMatrix4x4(), 0, pass);
            for (const GlbHeld &h : m_held) draw(m_parts[h.file], h.at, h.draw, pass);
        }
        glDepthMask(GL_TRUE); glDisable(GL_BLEND);
        glBindVertexArray(0);
        m_prog.release();
    }

    void draw(const Mesh &mesh, const QMatrix4x4 &at, float morph, int pass)
    {
        glBindVertexArray(mesh.vao);
        m_prog.setUniformValue("uModel", at);
        m_prog.setUniformValue("uSkin", mesh.model->skin.empty() ? 0.f : 1.f);
        m_prog.setUniformValue("uMorph", mesh.model->morph.empty() ? 0.f : morph);
        for (const GlbGroup &g : mesh.model->groups) {
            const GlbMaterial &m = mesh.model->materials[size_t(g.material)];
            if ((m.alpha == 2) != (pass == 1)) continue;
            const int t[5] = {m.tBase, m.tMr, m.tNormal, m.tEmissive, m.tOcclusion};
            for (int i = 0; i < 5; i++) { glActiveTexture(GLenum(GL_TEXTURE0 + i)); glBindTexture(GL_TEXTURE_2D, t[i] >= 0 && mesh.tex[size_t(t[i])] ? mesh.tex[size_t(t[i])] : m_white); }
            m_prog.setUniformValue("uBase", m.base[0], m.base[1], m.base[2], m.base[3]);
            m_prog.setUniformValue("uEmissive", m.emissive[0], m.emissive[1], m.emissive[2]);
            m_prog.setUniformValue("uPbr", m.metal, m.rough, m.normalScale, m.tOcclusion >= 0 ? m.occlusion : 0.f);
            m_prog.setUniformValue("uCoat", m.coat, m.coatRough, m.cut, float(m.alpha));
            m_prog.setUniformValue("uHas", m.tNormal >= 0 && mesh.tex[size_t(m.tNormal)] ? 1.f : 0.f, m.unlit ? 1.f : 0.f, 0.f, 0.f);
            if (m.twoSided) glDisable(GL_CULL_FACE); else { glEnable(GL_CULL_FACE); glCullFace(GL_BACK); }
            glDrawElements(GL_TRIANGLES, GLsizei(g.count), GL_UNSIGNED_INT, reinterpret_cast<const void *>(size_t(g.first) * 4));
        }
    }

    void dropMesh(Mesh &g)
    {
        if (g.vao) { glDeleteVertexArrays(1, &g.vao); glDeleteBuffers(3, g.buf); }
        for (GLuint t : g.tex) if (t) glDeleteTextures(1, &t);
        g = Mesh();
    }
    void dropModel()
    {
        dropMesh(m_main);
        for (auto &p : m_parts) dropMesh(p.second);
        m_parts.clear(); m_held.clear();
    }
    void drop()
    {
        if (!m_ready || !QOpenGLContext::currentContext()) return;
        dropModel();
        if (m_white) glDeleteTextures(1, &m_white);
        if (m_poseTex) glDeleteTextures(1, &m_poseTex);
        if (m_fullVao) { glDeleteVertexArrays(1, &m_fullVao); glDeleteBuffers(1, &m_fullBuf); }
    }

    std::shared_ptr<GlbModel> m_model;
    QOpenGLShaderProgram m_prog, m_back;
    QMatrix4x4 m_vp;
    QVector3D m_eye;
    bool m_ready = false, m_ok = false, m_fresh = false, m_done = false, m_dark = true;
    GLuint m_white = 0, m_poseTex = 0, m_fullVao = 0, m_fullBuf = 0;
    std::unique_ptr<View3DRelay> m_relay;
    Mesh m_main;
    std::map<QString, Mesh> m_parts;                         // armas ja na placa
    std::vector<GlbHeld> m_held;
    QHash<QString, std::shared_ptr<GlbModel>> m_weapons;
    std::vector<QMatrix4x4> m_world;
    std::vector<float> m_bones;
    size_t m_poseRows = 0;
    int m_clip = -1;
    float m_time = 0;
    float m_aniso = 0;
};

// ---------- item (linha da interface) ----------

View3D::View3D(QQuickItem *parent) : QQuickFramebufferObject(parent)
{
    setMirrorVertically(true);
    setAcceptedMouseButtons(Qt::AllButtons);
    setFlag(ItemIsFocusScope, false);
    setActiveFocusOnTab(true);
    m_timer.setInterval(15);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &View3D::step);
    m_animTimer.setInterval(16);
    m_animTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_animTimer, &QTimer::timeout, this, &View3D::tick);
    connect(this, &QQuickItem::visibleChanged, this, &View3D::runTick);
}

View3D::~View3D() { if (m_cancel) *m_cancel = true; }

QQuickFramebufferObject::Renderer *View3D::createRenderer() const { return new View3DRenderer; }

bool View3D::available() const
{
    return window() && window()->rendererInterface()->graphicsApi() == QSGRendererInterface::OpenGL;
}

QSGNode *View3D::updatePaintNode(QSGNode *n, UpdatePaintNodeData *d)
{
    return available() ? QQuickFramebufferObject::updatePaintNode(n, d) : nullptr;
}

void View3D::itemChange(ItemChange c, const ItemChangeData &d)
{
    if (c == ItemSceneChange) {
        if (d.window) {
            connect(d.window, &QQuickWindow::sceneGraphInitialized, this, &View3D::availableChanged, Qt::QueuedConnection);
            QMetaObject::invokeMethod(this, &View3D::availableChanged, Qt::QueuedConnection);
        }
    }
    QQuickFramebufferObject::itemChange(c, d);
}

void View3D::componentComplete() { QQuickFramebufferObject::componentComplete(); m_complete = true; load(); }

void View3D::setSource(const QString &s)
{
    if (s == m_source) return;
    m_source = s;
    emit sourceChanged();
    if (m_complete) load();
}

void View3D::setThumb(bool t)
{
    if (t == m_thumb) return;
    m_thumb = t;
    setAcceptedMouseButtons(t ? Qt::NoButton : Qt::AllButtons);
    setActiveFocusOnTab(!t);
    emit sourceChanged();
    if (m_complete) load();
}

void View3D::load()
{
    if (m_cancel) *m_cancel = true;      // a leitura anterior para sozinha; o resultado dela e ignorado pela senha
    m_model.reset();
    m_drawn = false; m_placed = false; m_error.clear(); m_keys.clear(); m_timer.stop();
    m_clips.clear(); m_weapons.clear(); m_clip = -1; m_time = 0; runTick();
    m_status = m_source.isEmpty() ? QStringLiteral("empty") : QStringLiteral("loading");
    emit statusChanged(); emit drawnChanged(); emit clipChanged(); emit timeChanged(); emit weaponChanged();
    update();
    if (m_source.isEmpty()) return;
    m_cancel = std::make_shared<std::atomic_bool>(false);
    const int ticket = ++m_ticket;
    QPointer<View3D> me(this);
    QThreadPool::globalInstance()->start([me, ticket, path = m_source, thumb = m_thumb, cancel = m_cancel] {
        auto m = GlbModel::load(path, thumb ? GlbModel::Thumb : GlbModel::Whole, *cancel);
        QMetaObject::invokeMethod(QCoreApplication::instance(), [me, ticket, m] {      // de volta na linha da interface
            if (!me || me->m_ticket != ticket) return;
            if (!m->error.isEmpty() || m->idx.empty()) { me->m_error = m->error; me->m_status = QStringLiteral("error"); }
            else { me->m_model = m; me->m_status = QStringLiteral("ready"); me->frame(); if (me->m_mode != "orbit") me->place(); }
            if (me->m_model) for (const GlbClip &c : m->clips) me->m_clips.append(QVariantMap{{"name", c.name}, {"family", c.family}, {"say", c.say}, {"weapon", c.weapon}, {"time", c.time}, {"number", c.number}});
            emit me->statusChanged();
            if (!me->m_clips.isEmpty()) me->setClip(0);
            me->update();
        }, Qt::QueuedConnection);
    });
}

// ---------- animacao ----------

static const double kRest = 0.6;      // movimento que nao e um ciclo: descansa no fim antes de repetir

double View3D::duration() const { return m_model && m_clip >= 0 ? double(m_model->clips[size_t(m_clip)].time) : 0; }
double View3D::time() const { return qMin(m_time, duration()); }

void View3D::setClip(int i)
{
    if (!m_model || i < -1 || i >= int(m_model->clips.size())) return;
    m_clip = i; m_time = 0;
    loadWeapons();
    runTick();
    emit clipChanged(); emit timeChanged(); emit weaponChanged();
    update();
}

void View3D::setPlaying(bool p) { if (p != m_playing) { m_playing = p; runTick(); emit playingChanged(); } }
void View3D::setSpeed(double s) { s = qBound(0.05, s, 4.0); if (!qFuzzyCompare(s, m_speed)) { m_speed = s; emit speedChanged(); } }
void View3D::setTime(double t) { m_time = qBound(0.0, t, duration()); emit timeChanged(); update(); }

void View3D::runTick()
{
    const bool on = m_playing && m_clip >= 0 && isVisible() && duration() > 0;
    if (on && !m_animTimer.isActive()) { m_animClock.restart(); m_animTimer.start(); }
    else if (!on) m_animTimer.stop();
}

void View3D::tick()
{
    if (!m_model || m_clip < 0) { m_animTimer.stop(); return; }
    const double all = duration() + (m_model->clips[size_t(m_clip)].loop ? 0 : kRest);
    m_time += qMin(0.25, double(m_animClock.nsecsElapsed()) * 1e-9) * m_speed;
    m_animClock.restart();
    if (m_time >= all) m_time = std::fmod(m_time, all);
    emit timeChanged();
    update();
}

// as armas ficam em weapons/ ao lado do modelo; cada uma e lida na primeira vez que um clipe a pede
void View3D::loadWeapons()
{
    const QString dir = QFileInfo(m_source).absolutePath() + "/weapons/";
    for (const QString &f : m_model->weaponFiles(m_clip)) {
        if (m_weapons.contains(f)) continue;
        m_weapons.insert(f, nullptr);
        QPointer<View3D> me(this);
        QThreadPool::globalInstance()->start([me, f, path = dir + f + ".glb", ticket = m_ticket, cancel = m_cancel] {
            auto m = GlbModel::load(path, GlbModel::Part, *cancel);
            QMetaObject::invokeMethod(QCoreApplication::instance(), [me, f, ticket, m] {
                if (!me || me->m_ticket != ticket) return;
                me->m_weapons.insert(f, m);
                emit me->weaponChanged();
                me->update();
            }, Qt::QueuedConnection);
        });
    }
}

QString View3D::weapon() const
{
    if (!m_model || m_clip < 0) return {};
    const QString w = m_model->clips[size_t(m_clip)].weapon;
    if (w.isEmpty()) return {};
    const QStringList files = m_model->weaponFiles(m_clip);
    if (files.isEmpty()) return QStringLiteral("%1: o arquivo não diz onde fica na mão").arg(w);
    QStringList names;
    for (const QString &f : files) {
        QString label = f;
        for (const GlbArm &a : m_model->arms) if (a.name == f) label = a.label;
        const auto m = m_weapons.value(f);
        if (m && m->idx.empty()) return QStringLiteral("%1: falta weapons/%2.glb").arg(label, f);
        if (m && std::any_of(m_model->arms.begin(), m_model->arms.end(), [&](const GlbArm &a) { return a.name == f; })) names << label;
    }
    return names.join(" e ");
}

int View3D::triangles() const { return m_model ? int(m_model->idx.size() / 3) : 0; }
QVector3D View3D::size() const { return m_model ? m_model->hi - m_model->lo : QVector3D(); }

void View3D::setMode(const QString &m)
{
    if (m == m_mode || (m != "orbit" && m != "walk" && m != "fly")) return;
    if (m == "fly" && m_mode == "orbit" && m_model) {      // sai voando de onde a camera estava
        const QVector3D e = eye(), d = (m_center - e).normalized();
        m_feet = e - QVector3D(0, kEye, 0);
        m_yaw = qRadiansToDegrees(std::atan2(d.x(), -d.z())); m_pitch = qRadiansToDegrees(std::asin(qBound(-1.f, d.y(), 1.f)));
        m_placed = true;
    }
    const bool fresh = m == "walk" && m_mode == "orbit";
    m_mode = m;
    m_keys.clear(); m_fall = 0;
    if (m_model && (fresh || !m_placed) && m != "orbit") place();
    if (m == "walk") { m_clock.restart(); m_timer.start(); }
    emit modeChanged();
    moved();
}

void View3D::frame()
{
    if (!m_model) return;
    if (m_mode != "orbit") { place(); moved(); return; }
    m_center = (m_model->lo + m_model->hi) / 2;
    const float r = qMax(0.05f, (m_model->hi - m_model->lo).length() / 2);
    m_az = m_model->front < 0 ? 145 : 35;
    m_el = r > 25 ? 32 : 16;
    m_dist = r / std::sin(qDegreesToRadians(kLens)) * (r > 25 ? 0.8f : 0.86f);
    if (!m_model->clips.empty()) m_dist *= 1.35f;      // folga para bracos, pernas e armas
    moved();
}

void View3D::place()
{
    const GlbModel &m = *m_model;
    const QVector3D s = m.hi - m.lo, c = (m.lo + m.hi) / 2;
    m_placed = true; m_pitch = 0; m_fall = 0;
    if (m.hasSpawn) m_feet = m.spawn;
    else if (qMax(s.x(), s.z()) < 40) m_feet = QVector3D(c.x(), m.lo.y(), m.front < 0 ? m.lo.z() - 3.5f : m.hi.z() + 3.5f);
    else {      // lugar grande: o ponto a ceu aberto mais perto do meio
        m_feet = QVector3D(c.x(), m.hi.y() + 1, c.z());
        for (float r = 0; r < qMax(s.x(), s.z()) / 2; r += 2) {
            bool ok = false;
            for (int k = 0; k < 16 && !ok; k++) {
                const float a = float(k) * float(M_PI) / 8, x = c.x() + r * std::cos(a), z = c.z() + r * std::sin(a);
                float y;
                if (!m.floorAt(x, z, m.lo.y() + s.y() * 0.25f, &y) || !m.openSky(x, z, y + 0.01f)) continue;
                const QVector3D p(x, y + kStep + 0.4f, z);
                if ((m.pushOut(p, 0.6f) - p).length() > 0.01f) continue;
                m_feet = QVector3D(x, y, z); ok = true;
            }
            if (ok) break;
        }
    }
    float y;
    if (m.floorAt(m_feet.x(), m_feet.z(), m_feet.y() + kStep, &y)) m_feet.setY(y);
    const QVector3D d = c - m_feet;
    m_yaw = std::hypot(d.x(), d.z()) < 0.5f ? 0 : qRadiansToDegrees(std::atan2(d.x(), -d.z()));
    if (qMax(s.x(), s.z()) < 40) return;
    float best = 0;      // lugar grande: comeca olhando para o lado mais livre, a rua, e nao para uma parede
    for (int k = 0; k < 16; k++) {
        const float a = float(k) * float(M_PI) / 8;
        float r = 0.5f;
        for (; r < 60; r += 0.5f) {
            const QVector3D p = m_feet + QVector3D(std::sin(a) * r, 1.4f, -std::cos(a) * r);
            if (p.x() < m.lo.x() || p.x() > m.hi.x() || p.z() < m.lo.z() || p.z() > m.hi.z() || (m.pushOut(p, 0.4f) - p).length() > 0.01f) break;
        }
        if (r > best) { best = r; m_yaw = qRadiansToDegrees(a); }
    }
}

QVector3D View3D::forward() const
{
    const float y = qDegreesToRadians(m_yaw), p = qDegreesToRadians(m_pitch);
    return {std::sin(y) * std::cos(p), std::sin(p), -std::cos(y) * std::cos(p)};
}

QVector3D View3D::eye() const
{
    if (m_mode != "orbit") return m_feet + QVector3D(0, kEye, 0);
    const float a = qDegreesToRadians(m_az), e = qDegreesToRadians(m_el);
    return m_center + QVector3D(std::sin(a) * std::cos(e), std::sin(e), std::cos(a) * std::cos(e)) * m_dist;
}

// a camera fica na origem (a malha chega ao desenho ja menos a posicao dela): sem tremor longe do zero
QMatrix4x4 View3D::viewProj(float aspect) const
{
    QMatrix4x4 p, v;
    const float r = m_model ? (m_model->hi - m_model->lo).length() / 2 : 1;
    if (m_mode == "orbit") {
        const bool part = m_free.width() > 60 && m_free.height() > 60 && width() > 0 && height() > 0;
        if (part) {      // a lente vale para a parte livre; o resto da tela continua a mesma imagem
            const QPointF c = m_free.center();
            p.translate(float(2 * c.x() / width() - 1), float(1 - 2 * c.y() / height()));
            p.scale(float(m_free.width() / width()), float(m_free.height() / height()));
            aspect = float(m_free.width() / m_free.height());
        }
        const float fov = aspect >= 1 ? 2 * kLens : qRadiansToDegrees(2 * std::atan(std::tan(qDegreesToRadians(kLens)) / aspect));
        p.perspective(fov, aspect, qMax(m_dist * 0.01f, (m_dist - r * 1.1f) * 0.5f), m_dist + r * 8 + 30);
        v.lookAt({}, m_center - eye(), {0, 1, 0});
    } else {
        p.perspective(66, aspect, 0.06f, r * 8 + 60);
        v.lookAt({}, forward(), {0, 1, 0});
    }
    return p * v;
}

void View3D::step()
{
    if (!m_model || m_mode == "orbit") { m_timer.stop(); return; }
    const QVector3D was = m_feet;
    float left = qMin(0.4f, float(m_clock.restart()) / 1000.f);
    bool going = true;
    for (; left > 0 && going; left -= 0.04f) going = advance(qMin(left, 0.04f));      // placa lenta: mais passos por quadro, na mesma velocidade
    if (!going) m_timer.stop();
    if (m_feet != was) moved();
}

bool View3D::advance(float dt)
{
    auto on = [&](int a, int b) { return m_keys.contains(a) || m_keys.contains(b); };
    const float f = float(on(Qt::Key_W, Qt::Key_Up)) - float(on(Qt::Key_S, Qt::Key_Down)), s = float(on(Qt::Key_D, Qt::Key_Right)) - float(on(Qt::Key_A, Qt::Key_Left));
    const QVector3D look = forward(), side = QVector3D::crossProduct(look, {0, 1, 0}).normalized();
    bool idle = f == 0 && s == 0;
    if (m_mode == "fly") {
        const float up = float(on(Qt::Key_E, Qt::Key_Space)) - float(on(Qt::Key_Q, Qt::Key_C)), v = qMax(3.f, size().length() * 0.12f) * (m_fast ? 3 : 1);
        idle = idle && up == 0;
        m_feet += (look * f + side * s + QVector3D(0, up, 0)).normalized() * v * dt;
    } else {
        const QVector3D flat = QVector3D(look.x(), 0, look.z()).normalized();
        QVector3D go = (flat * f + side * s).normalized() * (m_fast ? 5.5f : 2.2f) * dt;
        for (int k = 0; k < 2; k++) {      // meio passo por vez: nao atravessa parede fina
            m_feet += go / 2;
            for (float h : {kStep + kBody, 1.45f}) { const QVector3D c = m_feet + QVector3D(0, h, 0), q = m_model->pushOut(c, kBody); m_feet += QVector3D(q.x() - c.x(), 0, q.z() - c.z()); }
        }
        float y;
        if (!m_model->floorAt(m_feet.x(), m_feet.z(), m_feet.y() + kStep, &y)) y = m_model->lo.y();
        if (y >= m_feet.y() - 0.02f) { m_feet.setY(m_feet.y() + (y - m_feet.y()) * qMin(1.f, dt * 14)); m_fall = 0; idle = idle && qAbs(y - m_feet.y()) < 0.003f; }
        else { m_fall += 9.8f * dt; m_feet.setY(qMax(y, m_feet.y() - qMax(m_fall, 1.5f) * dt)); idle = false; }
    }
    return !idle;
}

void View3D::zoom(qreal steps)
{
    if (m_mode == "orbit") m_dist = qBound(0.02f, m_dist * float(std::pow(0.86, steps)), qMax(1.f, size().length() * 12));
    else if (m_mode == "fly") m_feet += forward() * float(steps) * qMax(0.3f, size().length() * 0.02f);
    else return;
    moved();
}

void View3D::mousePressEvent(QMouseEvent *e) { forceActiveFocus(Qt::MouseFocusReason); m_last = e->position(); e->accept(); }
void View3D::mouseReleaseEvent(QMouseEvent *e) { e->accept(); }
void View3D::mouseDoubleClickEvent(QMouseEvent *e) { if (m_mode == "orbit") frame(); e->accept(); }

void View3D::mouseMoveEvent(QMouseEvent *e)
{
    const QPointF d = e->position() - m_last;
    m_last = e->position();
    if (m_mode != "orbit") {
        m_yaw += float(d.x()) * 0.22f; m_pitch = qBound(-88.f, m_pitch - float(d.y()) * 0.22f, 88.f);
    } else if (e->buttons() & Qt::LeftButton && !(e->modifiers() & Qt::ShiftModifier)) {
        m_az -= float(d.x()) * 0.4f; m_el = qBound(-88.f, m_el + float(d.y()) * 0.4f, 88.f);
    } else {      // arrasta o centro
        const QVector3D look = (m_center - eye()).normalized(), side = QVector3D::crossProduct(look, {0, 1, 0}).normalized(), up = QVector3D::crossProduct(side, look);
        const float k = 2 * m_dist * std::tan(qDegreesToRadians(kLens)) / qMax(1.f, float(m_free.height() > 60 ? m_free.height() : height()));
        m_center += (up * float(d.y()) - side * float(d.x())) * k;
    }
    moved();
}

void View3D::wheelEvent(QWheelEvent *e)
{
    if (m_thumb) { e->ignore(); return; }
    zoom(e->angleDelta().y() / 120.0);
    e->accept();
}

void View3D::keyPressEvent(QKeyEvent *e)
{
    static const QSet<int> K = {Qt::Key_W, Qt::Key_A, Qt::Key_S, Qt::Key_D, Qt::Key_Up, Qt::Key_Down, Qt::Key_Left, Qt::Key_Right, Qt::Key_E, Qt::Key_Q, Qt::Key_C, Qt::Key_Space};
    m_fast = e->modifiers() & Qt::ShiftModifier || e->key() == Qt::Key_Shift;
    if (m_mode == "orbit" && !m_clips.isEmpty() && (e->key() == Qt::Key_Left || e->key() == Qt::Key_Right || e->key() == Qt::Key_Up || e->key() == Qt::Key_Down || e->key() == Qt::Key_Space)) {
        e->ignore();      // com animacoes, as setas trocam de movimento e o espaco pausa (Viewer3D.qml)
        return;
    }
    if (m_mode == "orbit" && (e->key() == Qt::Key_Left || e->key() == Qt::Key_Right || e->key() == Qt::Key_Up || e->key() == Qt::Key_Down)) {
        m_az += e->key() == Qt::Key_Left ? -6 : e->key() == Qt::Key_Right ? 6 : 0;
        m_el = qBound(-88.f, m_el + (e->key() == Qt::Key_Up ? 6.f : e->key() == Qt::Key_Down ? -6.f : 0.f), 88.f);
        moved();
    } else if (m_mode == "orbit" && (e->key() == Qt::Key_Plus || e->key() == Qt::Key_Equal || e->key() == Qt::Key_Minus)) zoom(e->key() == Qt::Key_Minus ? -1 : 1);
    else if (m_mode != "orbit" && K.contains(e->key())) {
        if (!e->isAutoRepeat()) m_keys.insert(e->key());
        if (!m_timer.isActive()) { m_clock.restart(); m_timer.start(); }
    } else if (e->key() != Qt::Key_Shift) { e->ignore(); return; }
    e->accept();
}

void View3D::keyReleaseEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Shift) m_fast = false;
    if (!e->isAutoRepeat()) m_keys.remove(e->key());
    e->accept();
}

void View3D::focusOutEvent(QFocusEvent *) { m_keys.clear(); m_fast = false; }
