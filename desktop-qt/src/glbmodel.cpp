#include "glbmodel.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMatrix4x4>
#include <QQuaternion>
#include <QUrl>
#include <QtEndian>
#include <cmath>
#include <cstring>
#include <map>
#include <thread>

namespace {

constexpr size_t kMaxTris = 20u * 1000 * 1000;

struct View {      // um accessor ja conferido: count elementos de comps numeros, a cada stride bytes
    const uchar *p = nullptr;
    qint64 count = 0;
    int comps = 0, type = 0, size = 0, stride = 0;
    bool norm = false;
    float at(qint64 i, int c) const
    {
        const uchar *q = p + i * stride + c * size;
        switch (type) {
        case 5120: { const float f = float(*reinterpret_cast<const qint8 *>(q)); return norm ? qMax(f / 127.f, -1.f) : f; }
        case 5121: return norm ? *q / 255.f : float(*q);
        case 5122: { const float f = float(qFromLittleEndian<qint16>(q)); return norm ? qMax(f / 32767.f, -1.f) : f; }
        case 5123: { const float f = float(qFromLittleEndian<quint16>(q)); return norm ? f / 65535.f : f; }
        case 5125: return float(qFromLittleEndian<quint32>(q));
        default: { float f; const quint32 u = qFromLittleEndian<quint32>(q); memcpy(&f, &u, 4); return std::isfinite(f) ? f : 0.f; }
        }
    }
    quint32 index(qint64 i) const
    {
        const uchar *q = p + i * stride;
        return size == 1 ? *q : size == 2 ? qFromLittleEndian<quint16>(q) : qFromLittleEndian<quint32>(q);
    }
};

struct Reader {
    QJsonObject j;
    QJsonArray accessors, views, nodes, meshes;
    QString dir;
    std::vector<QByteArray> buffers;

    QByteArray uri(const QString &u) const
    {
        if (u.startsWith("data:")) {
            const int c = u.indexOf(',');
            return c < 0 ? QByteArray() : u.left(c).endsWith(";base64") ? QByteArray::fromBase64(u.mid(c + 1).toLatin1()) : QByteArray::fromPercentEncoding(u.mid(c + 1).toLatin1());
        }
        const QString rel = QUrl::fromPercentEncoding(u.toUtf8());      // so arquivos ao lado do modelo
        if (rel.isEmpty() || rel.contains("..") || QDir::isAbsolutePath(rel) || rel.contains("://")) return {};
        QFile f(QDir(dir).filePath(rel));
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }
    bool span(int view, qint64 *off, qint64 *len, int *stride, int *buf) const
    {
        if (view < 0 || view >= views.size()) return false;
        const QJsonObject o = views[view].toObject();
        *buf = o["buffer"].toInt();
        *off = qint64(o["byteOffset"].toDouble());
        *len = qint64(o["byteLength"].toDouble());
        *stride = o["byteStride"].toInt();
        return *buf >= 0 && *buf < int(buffers.size()) && *off >= 0 && *len > 0 && *stride >= 0 && *off <= buffers[*buf].size() && *len <= buffers[*buf].size() - *off;
    }
    bool get(const QJsonValue &id, View *w, int comps) const
    {
        const int i = id.toInt(-1);
        if (i < 0 || i >= accessors.size()) return false;
        const QJsonObject a = accessors[i].toObject();
        static const std::map<QString, int> N = {{"SCALAR", 1}, {"VEC2", 2}, {"VEC3", 3}, {"VEC4", 4}, {"MAT4", 16}};
        const auto n = N.find(a["type"].toString());
        w->type = a["componentType"].toInt();
        w->size = w->type == 5120 || w->type == 5121 ? 1 : w->type == 5122 || w->type == 5123 ? 2 : w->type == 5125 || w->type == 5126 ? 4 : 0;
        w->count = qint64(a["count"].toDouble());
        w->norm = a["normalized"].toBool();
        qint64 off, len; int stride, buf;
        if (n == N.end() || n->second < comps || !w->size || w->count <= 0 || !span(a["bufferView"].toInt(-1), &off, &len, &stride, &buf)) return false;
        w->comps = n->second;
        const qint64 el = qint64(w->comps) * w->size, at = qint64(a["byteOffset"].toDouble());
        w->stride = stride ? stride : int(el);
        if (at < 0 || at > len || w->count > len || (w->count - 1) * w->stride + el > len - at) return false;
        w->p = reinterpret_cast<const uchar *>(buffers[buf].constData()) + off + at;
        return true;
    }
};

void vec(const QJsonValue &v, float *o, int n)
{
    const QJsonArray a = v.toArray();
    for (int i = 0; i < n && i < a.size(); i++) o[i] = float(a[i].toDouble(o[i]));
}

QMatrix4x4 localOf(const QJsonObject &n)
{
    QMatrix4x4 m;
    if (n.contains("matrix")) {
        float a[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        vec(n["matrix"], a, 16);
        return QMatrix4x4(a).transposed();      // o arquivo guarda por colunas
    }
    float t[3] = {0, 0, 0}, r[4] = {0, 0, 0, 1}, s[3] = {1, 1, 1};
    vec(n["translation"], t, 3); vec(n["rotation"], r, 4); vec(n["scale"], s, 3);
    m.translate(t[0], t[1], t[2]);
    m.rotate(QQuaternion(r[3], r[0], r[1], r[2]));
    m.scale(s[0], s[1], s[2]);
    return m;
}

quint8 byteOf(float f) { return quint8(qBound(0.f, f, 1.f) * 255.f + 0.5f); }

}  // namespace

std::shared_ptr<GlbModel> GlbModel::load(const QString &path, bool thumb, const std::atomic_bool &cancel)
{
    auto M = std::make_shared<GlbModel>();
    auto fail = [&](const QString &e) { M->error = e; M->v.clear(); M->idx.clear(); return M; };
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return fail(QStringLiteral("Não consegui abrir o arquivo."));
    const QByteArray raw = f.readAll();
    f.close();
    auto u32 = [&](qint64 o) { return qint64(qFromLittleEndian<quint32>(raw.constData() + o)); };
    if (raw.size() < 20 || u32(0) != 0x46546C67 || u32(4) != 2 || u32(16) != 0x4E4F534A || u32(12) > raw.size() - 20) return fail(QStringLiteral("O arquivo não é um .glb válido."));
    Reader r;
    r.dir = QFileInfo(path).absolutePath();
    const qint64 jl = u32(12), bin = 20 + jl;
    r.j = QJsonDocument::fromJson(QByteArray::fromRawData(raw.constData() + 20, jl)).object();
    if (r.j.isEmpty()) return fail(QStringLiteral("A descrição do .glb está com defeito."));
    for (const QJsonValue &e : r.j["extensionsRequired"].toArray())
        if (e.toString().contains("draco") || e.toString().contains("meshopt") || e.toString().contains("basisu"))
            return fail(QStringLiteral("O .glb usa uma compressão que o visualizador não abre (%1).").arg(e.toString()));
    QByteArray chunk;
    if (bin + 8 <= raw.size() && u32(bin) <= raw.size() - bin - 8) chunk = QByteArray::fromRawData(raw.constData() + bin + 8, u32(bin));
    for (const QJsonValue &b : r.j["buffers"].toArray()) {
        const QString u = b.toObject()["uri"].toString();
        r.buffers.push_back(u.isEmpty() ? chunk : r.uri(u));
    }
    r.accessors = r.j["accessors"].toArray(); r.views = r.j["bufferViews"].toArray();
    r.nodes = r.j["nodes"].toArray(); r.meshes = r.j["meshes"].toArray();

    // materiais
    const QJsonArray textures = r.j["textures"].toArray(), images = r.j["images"].toArray();
    struct Uv { int set = 0; float off[2] = {0, 0}, scale[2] = {1, 1}, rot = 0; };
    std::vector<Uv> uvs;
    M->images.resize(size_t(images.size()));
    std::vector<quint8> used(size_t(images.size()), 0);
    auto tex = [&](const QJsonValue &v, bool srgb, Uv *uv) {
        const QJsonObject o = v.toObject();
        const int t = o["index"].toInt(-1);
        if (t < 0 || t >= textures.size()) return -1;
        const QJsonObject to = textures[t].toObject();
        const int s = to["source"].toInt(to["extensions"].toObject()["EXT_texture_webp"].toObject()["source"].toInt(-1));
        if (s < 0 || s >= images.size()) return -1;
        used[size_t(s)] = 1;
        if (srgb) M->images[size_t(s)].srgb = true;
        if (uv) {
            uv->set = o["texCoord"].toInt();
            const QJsonObject x = o["extensions"].toObject()["KHR_texture_transform"].toObject();
            vec(x["offset"], uv->off, 2); vec(x["scale"], uv->scale, 2); uv->rot = float(x["rotation"].toDouble());
        }
        return s;
    };
    for (const QJsonValue &mv : r.j["materials"].toArray()) {
        const QJsonObject m = mv.toObject(), p = m["pbrMetallicRoughness"].toObject(), x = m["extensions"].toObject();
        GlbMaterial g; Uv uv;
        vec(p["baseColorFactor"], g.base, 4); vec(m["emissiveFactor"], g.emissive, 3);
        g.metal = float(p["metallicFactor"].toDouble(1)); g.rough = float(p["roughnessFactor"].toDouble(1));
        g.tEmissive = tex(m["emissiveTexture"], true, &uv);
        g.tNormal = tex(m["normalTexture"], false, &uv);
        g.tMr = tex(p["metallicRoughnessTexture"], false, &uv);
        g.tOcclusion = tex(m["occlusionTexture"], false, nullptr);
        g.tBase = tex(p["baseColorTexture"], true, &uv);      // por ultimo: a colocacao da cor vale para as outras
        g.normalScale = float(m["normalTexture"].toObject()["scale"].toDouble(1));
        g.occlusion = float(m["occlusionTexture"].toObject()["strength"].toDouble(1));
        const float es = float(x["KHR_materials_emissive_strength"].toObject()["emissiveStrength"].toDouble(1));
        for (float &e : g.emissive) e *= es;
        g.coat = float(x["KHR_materials_clearcoat"].toObject()["clearcoatFactor"].toDouble(0));
        g.coatRough = float(x["KHR_materials_clearcoat"].toObject()["clearcoatRoughnessFactor"].toDouble(0));
        const QString a = m["alphaMode"].toString();
        g.alpha = a == "MASK" ? 1 : a == "BLEND" ? 2 : 0;
        g.cut = float(m["alphaCutoff"].toDouble(0.5));
        const float tr = float(x["KHR_materials_transmission"].toObject()["transmissionFactor"].toDouble(0));
        if (tr > 0 && g.alpha == 0) { g.alpha = 2; g.base[3] = 1 - 0.8f * qMin(tr, 1.f); }
        g.twoSided = m["doubleSided"].toBool();
        g.unlit = x.contains("KHR_materials_unlit");
        g.soft = m["extras"].toObject()["surface"].toString() == "foliage";
        M->materials.push_back(g); uvs.push_back(uv);
    }
    M->materials.push_back(GlbMaterial());      // malha sem material
    M->materials.back().metal = 0; M->materials.back().rough = 0.8f;
    uvs.push_back(Uv());

    // arvore de nos: posicao no mundo, dono de cada no e portas (quem anda passa por elas)
    const int nn = r.nodes.size();
    std::vector<QMatrix4x4> world(static_cast<size_t>(nn));
    std::vector<quint8> seen(size_t(nn), 0), door(size_t(nn), 0);
    std::vector<int> order;
    bool vehicle = false;
    float wheelZ = 0;
    std::vector<std::pair<int, int>> stack;      // no, pai
    const QJsonArray scenes = r.j["scenes"].toArray();
    for (const QJsonValue &n : scenes.at(r.j["scene"].toInt()).toObject()["nodes"].toArray()) stack.push_back({n.toInt(-1), -1});
    if (scenes.isEmpty()) {
        std::vector<quint8> child(size_t(nn), 0);
        for (const QJsonValue &n : r.nodes) for (const QJsonValue &c : n.toObject()["children"].toArray()) if (c.toInt(-1) >= 0 && c.toInt() < nn) child[size_t(c.toInt())] = 1;
        for (int i = 0; i < nn; i++) if (!child[size_t(i)]) stack.push_back({i, -1});
    }
    while (!stack.empty()) {
        const auto [i, up] = stack.back(); stack.pop_back();
        if (i < 0 || i >= nn || seen[size_t(i)]) continue;
        seen[size_t(i)] = 1;
        const QJsonObject n = r.nodes[i].toObject();
        world[size_t(i)] = up < 0 ? localOf(n) : world[size_t(up)] * localOf(n);
        const QString name = n["name"].toString();
        door[size_t(i)] = (up >= 0 && door[size_t(up)]) || name.startsWith("door_");
        if (name == "wheel_lf" || name == "wheel_fl") { vehicle = true; wheelZ = world[size_t(i)](2, 3); }
        const QJsonObject w = n["extras"].toObject()["world"].toObject();
        if (!w.isEmpty() && M->kind.isEmpty()) {
            M->kind = w["kind"].toString();
            if (w["spawn"].toArray().size() == 3) { float s[3] = {0, 0, 0}; vec(w["spawn"], s, 3); M->spawn = world[size_t(i)].map(QVector3D(s[0], s[1], s[2])); M->hasSpawn = true; }
        }
        order.push_back(i);
        for (const QJsonValue &c : n["children"].toArray()) stack.push_back({c.toInt(-1), i});
    }
    if (vehicle && M->kind.isEmpty()) M->kind = "vehicle";

    std::vector<std::vector<quint32>> bucket(M->materials.size());
    std::vector<std::vector<quint8>> softOf(M->materials.size());
    size_t total = 0;
    const QJsonArray skins = r.j["skins"].toArray();
    for (int ni : order) {
        if (cancel) return fail({});
        const QJsonObject n = r.nodes[ni].toObject();
        if (!n.contains("mesh")) continue;
        const QMatrix4x4 &W = world[size_t(ni)];
        // pele: a posicao vem das juntas, nao do no
        std::vector<QMatrix4x4> joints;
        if (n.contains("skin")) {
            const QJsonObject s = skins.at(n["skin"].toInt(-1)).toObject();
            View ib; const bool has = r.get(s["inverseBindMatrices"], &ib, 16);
            int k = 0;
            for (const QJsonValue &jv : s["joints"].toArray()) {
                QMatrix4x4 m;
                if (has && k < ib.count) { float a[16]; for (int c = 0; c < 16; c++) a[c] = ib.at(k, c); m = QMatrix4x4(a).transposed(); }
                const int q = jv.toInt(-1);
                joints.push_back(q >= 0 && q < nn ? world[size_t(q)] * m : m);
                k++;
            }
        }
        for (const QJsonValue &pv : r.meshes.at(n["mesh"].toInt(-1)).toObject()["primitives"].toArray()) {
            const QJsonObject p = pv.toObject(), at = p["attributes"].toObject();
            const int mode = p["mode"].toInt(4);
            View P, N, T, C, J, G, I;
            if (mode < 4 || mode > 6 || !r.get(at["POSITION"], &P, 3)) continue;
            int mat = p["material"].toInt(-1);
            if (mat < 0 || mat >= int(M->materials.size())) mat = int(M->materials.size()) - 1;
            const Uv &uv = uvs[size_t(mat)];
            const bool hn = r.get(at["NORMAL"], &N, 3) && N.count >= P.count, ht = r.get(at[QString("TEXCOORD_%1").arg(uv.set)], &T, 2) && T.count >= P.count,
                       hc = r.get(at["COLOR_0"], &C, 3) && C.count >= P.count,
                       hs = !joints.empty() && r.get(at["JOINTS_0"], &J, 4) && r.get(at["WEIGHTS_0"], &G, 4) && J.count >= P.count && G.count >= P.count;
            const bool hi = p.contains("indices");
            if (hi && !r.get(p["indices"], &I, 1)) continue;
            const qint64 ni2 = hi ? I.count : P.count;
            total += size_t(mode == 4 ? ni2 / 3 : qMax<qint64>(0, ni2 - 2));
            if (total > kMaxTris || M->v.size() + size_t(P.count) > 0xfffffff0u) return fail(QStringLiteral("O modelo é grande demais para o visualizador (mais de 20 milhões de triângulos)."));
            const quint32 base = quint32(M->v.size());
            M->v.resize(M->v.size() + size_t(P.count));
            const QMatrix3x3 nm = W.normalMatrix();
            const float cr = std::cos(uv.rot), sr = std::sin(uv.rot);
            for (qint64 i = 0; i < P.count; i++) {
                GlbVertex &o = M->v[base + size_t(i)];
                QVector3D a(P.at(i, 0), P.at(i, 1), P.at(i, 2)), b = hn ? QVector3D(N.at(i, 0), N.at(i, 1), N.at(i, 2)) : QVector3D();
                if (hs) {
                    QVector3D sa, sb; float sw = 0;
                    for (int k = 0; k < 4; k++) {
                        const float w = G.at(i, k); const size_t q = size_t(J.at(i, k));
                        if (w <= 0 || q >= joints.size()) continue;
                        sa += joints[q].map(a) * w; sb += joints[q].mapVector(b) * w; sw += w;
                    }
                    if (sw > 0) { a = sa / sw; b = sb; }
                } else {
                    a = W.map(a);
                    b = QVector3D(nm(0, 0) * b.x() + nm(0, 1) * b.y() + nm(0, 2) * b.z(), nm(1, 0) * b.x() + nm(1, 1) * b.y() + nm(1, 2) * b.z(), nm(2, 0) * b.x() + nm(2, 1) * b.y() + nm(2, 2) * b.z());
                }
                b.normalize();
                for (int k = 0; k < 3; k++) { o.p[k] = a[k]; o.n[k] = b[k]; }
                const float tu = ht ? T.at(i, 0) * uv.scale[0] : 0, tv = ht ? T.at(i, 1) * uv.scale[1] : 0;
                o.uv[0] = cr * tu + sr * tv + uv.off[0]; o.uv[1] = -sr * tu + cr * tv + uv.off[1];
                for (int k = 0; k < 4; k++) o.c[k] = !hc || k >= C.comps ? 255 : byteOf(C.at(i, k) / (C.type == 5126 || C.norm ? 1.f : C.type == 5121 ? 255.f : 65535.f));
            }
            const bool flip = !hs && W.determinant() < 0;
            std::vector<quint32> &B = bucket[size_t(mat)];
            const size_t from = B.size();
            auto tri = [&](qint64 a, qint64 b, qint64 c) {
                quint32 q[3] = {hi ? I.index(a) : quint32(a), hi ? I.index(b) : quint32(b), hi ? I.index(c) : quint32(c)};
                if (q[0] >= P.count || q[1] >= P.count || q[2] >= P.count) return;
                if (flip) std::swap(q[1], q[2]);
                for (quint32 k : q) B.push_back(base + k);
                softOf[size_t(mat)].push_back(door[size_t(ni)] || M->materials[size_t(mat)].soft);
            };
            if (mode == 4) for (qint64 i = 0; i + 2 < ni2; i += 3) tri(i, i + 1, i + 2);
            else if (mode == 5) for (qint64 i = 0; i + 2 < ni2; i++) i & 1 ? tri(i + 1, i, i + 2) : tri(i, i + 1, i + 2);
            else for (qint64 i = 1; i + 1 < ni2; i++) tri(0, i, i + 1);
            if (!hn) {      // sem normais no arquivo: media das faces, pela area
                auto pos = [&](quint32 k) { const float *q = M->v[k].p; return QVector3D(q[0], q[1], q[2]); };
                for (size_t i = from; i < B.size(); i += 3) {
                    const QVector3D a = pos(B[i]), c = QVector3D::crossProduct(pos(B[i + 1]) - a, pos(B[i + 2]) - a);
                    for (int k = 0; k < 3; k++) for (int x = 0; x < 3; x++) M->v[B[i + size_t(k)]].n[x] += c[x];
                }
                for (qint64 i = 0; i < P.count; i++) { float *q = M->v[base + size_t(i)].n; const QVector3D c = QVector3D(q[0], q[1], q[2]).normalized(); for (int x = 0; x < 3; x++) q[x] = c[x]; }
            }
        }
    }
    std::vector<quint8> soft;
    for (size_t m = 0; m < bucket.size(); m++) {
        if (bucket[m].empty()) continue;
        M->groups.push_back({int(m), quint32(M->idx.size()), quint32(bucket[m].size())});
        M->idx.insert(M->idx.end(), bucket[m].begin(), bucket[m].end());
        soft.insert(soft.end(), softOf[m].begin(), softOf[m].end());
        std::vector<quint32>().swap(bucket[m]);
    }
    if (M->idx.empty()) return fail(QStringLiteral("O arquivo não tem nenhuma malha para mostrar."));
    M->lo = QVector3D(1e30f, 1e30f, 1e30f); M->hi = -M->lo;
    for (quint32 i : M->idx) for (int k = 0; k < 3; k++) { M->lo[k] = qMin(M->lo[k], M->v[i].p[k]); M->hi[k] = qMax(M->hi[k], M->v[i].p[k]); }

    if (vehicle) M->front = wheelZ < (M->lo.z() + M->hi.z()) / 2 ? -1 : 1;

    // texturas: o lado maximo cai ate o conjunto caber no teto, para nao disputar a memoria da placa com o modelo de linguagem
    std::vector<QByteArray> data(M->images.size());
    std::vector<QSize> size(M->images.size());
    for (size_t i = 0; i < data.size(); i++) {
        if (!used[i]) continue;
        const QJsonObject o = images[int(i)].toObject();
        qint64 off, len; int stride, buf;
        if (o.contains("bufferView")) { if (r.span(o["bufferView"].toInt(-1), &off, &len, &stride, &buf)) data[i] = QByteArray::fromRawData(r.buffers[size_t(buf)].constData() + off, len); }
        else data[i] = r.uri(o["uri"].toString());
        QBuffer b(&data[i]); b.open(QIODevice::ReadOnly);
        size[i] = QImageReader(&b).size();
    }
    int side = thumb ? 512 : 2048;
    const double cap = (thumb ? 48.0 : 384.0) * 1048576;
    for (; side > 64; side /= 2) {
        double s = 0;
        for (const QSize &z : size) if (z.isValid()) { const QSize q = z.width() > side || z.height() > side ? z.scaled(side, side, Qt::KeepAspectRatio) : z; s += q.width() * double(q.height()) * 4 * 4 / 3; }
        if (s <= cap) break;
    }
    std::atomic_size_t next{0};
    auto work = [&] {
        for (size_t i; (i = next++) < data.size() && !cancel; ) {
            if (data[i].isEmpty()) continue;
            QImage im = QImage::fromData(data[i]);
            if (im.isNull()) continue;
            if (im.width() > side || im.height() > side) im = im.scaled(side, side, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            M->images[i].im = im.convertToFormat(QImage::Format_RGBA8888);
        }
    };
    std::vector<std::thread> pool;
    for (int i = 0; i < 3 && data.size() > 2; i++) pool.emplace_back(work);
    work();
    for (std::thread &t : pool) t.join();
    if (!thumb && !cancel) M->buildGrid(soft);
    return M;
}

void GlbModel::buildGrid(const std::vector<quint8> &soft)
{
    const float ex = hi.x() - lo.x(), ez = hi.z() - lo.z();
    m_cell = qMax(0.5f, qMax(ex, ez) / 400.f);
    m_nx = int(ex / m_cell) + 1; m_nz = int(ez / m_cell) + 1;
    m_start.assign(size_t(m_nx) * size_t(m_nz) + 1, 0);
    auto cells = [&](size_t t, auto f) {
        const float *a = v[idx[t * 3]].p, *b = v[idx[t * 3 + 1]].p, *c = v[idx[t * 3 + 2]].p;
        const int x0 = int((qMin(a[0], qMin(b[0], c[0])) - lo.x()) / m_cell), x1 = int((qMax(a[0], qMax(b[0], c[0])) - lo.x()) / m_cell),
                  z0 = int((qMin(a[2], qMin(b[2], c[2])) - lo.z()) / m_cell), z1 = int((qMax(a[2], qMax(b[2], c[2])) - lo.z()) / m_cell);
        for (int z = qMax(0, z0); z <= z1 && z < m_nz; z++) for (int x = qMax(0, x0); x <= x1 && x < m_nx; x++) f(size_t(z) * size_t(m_nx) + size_t(x));
    };
    const size_t nt = idx.size() / 3;
    for (size_t t = 0; t < nt; t++) if (!soft[t]) cells(t, [&](size_t c) { m_start[c + 1]++; });
    for (size_t i = 1; i < m_start.size(); i++) m_start[i] += m_start[i - 1];
    m_tris.resize(m_start.back());
    std::vector<quint32> at(m_start.begin(), m_start.end() - 1);
    for (size_t t = 0; t < nt; t++) if (!soft[t]) cells(t, [&](size_t c) { m_tris[at[c]++] = quint32(t); });
}

template <class F> void GlbModel::nearby(float x0, float z0, float x1, float z1, F f) const
{
    if (!m_nx || x1 < lo.x() || z1 < lo.z() || x0 > hi.x() || z0 > hi.z()) return;
    const int a = qMax(0, int((x0 - lo.x()) / m_cell)), b = qMin(m_nx - 1, int((x1 - lo.x()) / m_cell)), c = qMax(0, int((z0 - lo.z()) / m_cell)), d = qMin(m_nz - 1, int((z1 - lo.z()) / m_cell));
    for (int z = c; z <= d; z++) for (int x = a; x <= b; x++) {
        const size_t k = size_t(z) * size_t(m_nx) + size_t(x);
        for (quint32 i = m_start[k]; i < m_start[k + 1]; i++) {
            const size_t t = size_t(m_tris[i]) * 3;
            const float *p = v[idx[t]].p, *q = v[idx[t + 1]].p, *r = v[idx[t + 2]].p;
            f(QVector3D(p[0], p[1], p[2]), QVector3D(q[0], q[1], q[2]), QVector3D(r[0], r[1], r[2]));
        }
    }
}

// altura do triangulo na vertical de (x, z)
static bool heightIn(const QVector3D &a, const QVector3D &b, const QVector3D &c, float x, float z, float *y)
{
    const float d = (b.z() - c.z()) * (a.x() - c.x()) + (c.x() - b.x()) * (a.z() - c.z());
    if (std::fabs(d) < 1e-9f) return false;
    const float u = ((b.z() - c.z()) * (x - c.x()) + (c.x() - b.x()) * (z - c.z())) / d, w = ((c.z() - a.z()) * (x - c.x()) + (a.x() - c.x()) * (z - c.z())) / d;
    if (u < -1e-4f || w < -1e-4f || u + w > 1.0001f) return false;
    *y = u * a.y() + w * b.y() + (1 - u - w) * c.y();
    return true;
}

bool GlbModel::floorAt(float x, float z, float fromY, float *y) const
{
    bool ok = false;
    nearby(x, z, x, z, [&](const QVector3D &a, const QVector3D &b, const QVector3D &c) {
        float h;
        if (heightIn(a, b, c, x, z, &h) && h <= fromY && (!ok || h > *y)) { *y = h; ok = true; }
    });
    return ok;
}

bool GlbModel::openSky(float x, float z, float y) const
{
    float h = 0;
    return !floorAt(x, z, 1e30f, &h) || h <= y;
}

// ponto do triangulo mais perto de p
static QVector3D closest(const QVector3D &p, const QVector3D &a, const QVector3D &b, const QVector3D &c)
{
    const auto dot = [](const QVector3D &x, const QVector3D &y) { return QVector3D::dotProduct(x, y); };
    const QVector3D ab = b - a, ac = c - a, ap = p - a;
    const float d1 = dot(ab, ap), d2 = dot(ac, ap);
    if (d1 <= 0 && d2 <= 0) return a;
    const QVector3D bp = p - b;
    const float d3 = dot(ab, bp), d4 = dot(ac, bp);
    if (d3 >= 0 && d4 <= d3) return b;
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) return a + ab * (d1 / (d1 - d3));
    const QVector3D cp = p - c;
    const float d5 = dot(ab, cp), d6 = dot(ac, cp);
    if (d6 >= 0 && d5 <= d6) return c;
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) return a + ac * (d2 / (d2 - d6));
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) return b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)));
    const float s = va + vb + vc;
    return s == 0 ? a : a + ab * (vb / s) + ac * (vc / s);
}

QVector3D GlbModel::pushOut(QVector3D p, float r) const
{
    for (int pass = 0; pass < 3; pass++) {
        QVector3D worst; float dist = r;
        nearby(p.x() - r, p.z() - r, p.x() + r, p.z() + r, [&](const QVector3D &a, const QVector3D &b, const QVector3D &c) {
            if (qMin(a.y(), qMin(b.y(), c.y())) > p.y() + r || qMax(a.y(), qMax(b.y(), c.y())) < p.y() - r) return;
            QVector3D d = p - closest(p, a, b, c);
            const float full = d.length();
            d.setY(0);
            if (full < dist && d.length() > 1e-5f) { dist = full; worst = d.normalized(); }
        });
        if (dist >= r) break;
        p += worst * (r - dist + 1e-3f);
    }
    return p;
}
