# Roda dentro do Blender: pecas para fazer veiculo de chapa por script (docs/studio/fivem.md). Eixos: +Y e a frente, +X a direita, Z para cima, em
# metros, como o formato de veiculo do GTA V pede. Cada peca nasce presa a um osso; os nomes dos ossos sao os do jogo.
import bpy, bmesh, math
import numpy as np
from mathutils import Vector, Matrix


class Level:
    """quanto detalhe entra: 0 = o mais fino (_hi), 4 = o mais longe"""
    def __init__(self, n):
        self.n = n
        self.bevel = (3, 2, 1, 0, 0)[n]                  # segmentos do chanfro
        self.ring = (96, 64, 40, 20, 12)[n]              # segmentos da roda
        self.tread = n < 2
        self.pitch = (64, 40)[n] if n < 2 else 0         # blocos da banda de rodagem
        self.small = n < 2                               # parafusos, filetes, limpador
        self.inside = n < 4
        self.round = (4, 2, 1, 0, 0)[n]                  # almofadas dos bancos


class Kit:
    def __init__(self, level):
        self.q, self.parts, self.bones, self.mats = Level(level), [], {}, {}

    # ---- ossos e materiais
    def bone(self, name, parent, at):
        self.bones[name] = (parent, Vector(at))

    def mat(self, name, color, metal=0.0, rough=.5, coat=0.0, emit=0.0, alpha=1.0, **extra):
        m = bpy.data.materials.new(name)
        m.use_nodes = True
        b = m.node_tree.nodes["Principled BSDF"]
        b.inputs["Base Color"].default_value = (*color, 1)
        b.inputs["Metallic"].default_value = metal
        b.inputs["Roughness"].default_value = rough
        b.inputs["Coat Weight"].default_value = coat
        b.inputs["Coat Roughness"].default_value = .02
        b.inputs["Alpha"].default_value = alpha
        if emit:
            b.inputs["Emission Color"].default_value = (*color, 1)
            b.inputs["Emission Strength"].default_value = emit
        if alpha < 1:
            m.surface_render_method = "BLENDED"
        m.use_backface_culling = alpha >= 1
        m.diffuse_color = (*color, alpha)
        if extra:
            m["katana"] = extra
        self.mats[name] = m
        return m

    # ---- acabamento comum
    def add(self, bm, bone, mats, bevel=0.0, solid=0.0, angle=22, inner=None, name=None, flat=False, weld=True, keep=False):
        """bm vira objeto do osso. solid = espessura para dentro; bevel = raio do chanfro"""
        me = bpy.data.meshes.new(name or bone)
        if weld:
            bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
        bm.to_mesh(me)
        bm.free()
        ob = bpy.data.objects.new(name or bone, me)
        bpy.context.collection.objects.link(ob)
        for m in ([mats] if isinstance(mats, str) else mats):
            me.materials.append(self.mats[m])
        if solid:
            s = ob.modifiers.new("solid", "SOLIDIFY")
            s.thickness, s.offset, s.use_even_offset, s.use_quality_normals = solid, -1, True, True
            if inner is not None:
                s.material_offset = inner
        if bevel and self.q.bevel:
            b = ob.modifiers.new("bevel", "BEVEL")
            b.width, b.segments, b.limit_method, b.angle_limit = bevel, self.q.bevel, "ANGLE", math.radians(angle)
            b.use_clamp_overlap, b.miter_outer = True, "MITER_SHARP"
        if not flat:
            for p in me.polygons:
                p.use_smooth = True
            if not keep:
                n = ob.modifiers.new("normal", "WEIGHTED_NORMAL")
                n.keep_sharp, n.weight = True, 100
                for e in ob.data.edges:
                    e.use_edge_sharp = False
                if not (bevel and self.q.bevel):         # sem chanfro a quina fica viva
                    self.sharp(ob, angle)
        if ob.modifiers:
            dg = bpy.context.evaluated_depsgraph_get()
            new = bpy.data.meshes.new_from_object(ob.evaluated_get(dg), preserve_all_data_layers=True, depsgraph=dg)
            ob.modifiers.clear()
            ob.data = new
            bpy.data.meshes.remove(me)
        self.parts.append((ob, bone, name))
        return ob

    @staticmethod
    def sharp(ob, angle):
        bm = bmesh.new()
        bm.from_mesh(ob.data)
        for e in bm.edges:
            if len(e.link_faces) != 2 or e.calc_face_angle(0) > math.radians(angle):
                e.smooth = False
        bm.to_mesh(ob.data)
        bm.free()

    # ---- chapa: regioes de um plano (u, v) levadas ao espaco por fn, cortadas nas dobras
    def sheet(self, bone, mat, regions, fn, out, cuts=(), gap=.004, solid=.012, bevel=.0025, inner=None, name=None, angle=22, uv=None):
        bm = bmesh.new()
        if not isinstance(regions[0], tuple) or not callable(regions[0][1]):
            regions = [(r, fn, cuts) for r in regions]
        for poly, f, cs in regions:
            t = bmesh.new()
            t.faces.new([t.verts.new((p[0], p[1], 0)) for p in inset(poly, gap / 2)])
            for (pu, pv), (nu, nv) in cs:
                bmesh.ops.bisect_plane(t, geom=t.verts[:] + t.edges[:] + t.faces[:], plane_co=(pu, pv, 0), plane_no=(nu, nv, 0), dist=1e-6)
            for v in t.verts:
                v.co = f(v.co.x, v.co.y)
            t.normal_update()
            n = Vector()
            for g in t.faces:
                n += g.normal * g.calc_area()
            if n.dot(Vector(out)) < 0:
                bmesh.ops.reverse_faces(t, faces=t.faces)
            m = bpy.data.meshes.new("t")
            t.to_mesh(m)
            t.free()
            bm.from_mesh(m)
            bpy.data.meshes.remove(m)
        return self.add(bm, bone, mat, bevel, solid, angle, inner, name)

    # ---- solidos
    def box(self, bone, mat, center, size, bevel=.006, rot=None, taper=None, name=None, angle=30):
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1)
        for v in bm.verts:
            if taper and v.co.z > 0:
                v.co.x *= taper[0]
                v.co.y *= taper[1]
            v.co = Vector((v.co.x * size[0], v.co.y * size[1], v.co.z * size[2]))
            if rot:
                v.co = Matrix.Rotation(math.radians(rot[1]), 3, rot[0]) @ v.co
            v.co += Vector(center)
        return self.add(bm, bone, mat, min(bevel, min(size) * .45), name=name, angle=angle)

    def prism(self, bone, mat, poly, axis, a, b, bevel=.004, name=None, angle=25):
        """poligono 2D extrudado ao longo de axis (0 = x: poly em y,z; 1 = y: poly em x,z; 2 = z: poly em x,y)"""
        bm = bmesh.new()
        put = lambda p, h: ((h, p[0], p[1]), (p[0], h, p[1]), (p[0], p[1], h))[axis]
        r = [[bm.verts.new(put(p, h)) for p in poly] for h in (a, b)]
        bm.faces.new(r[0])
        bm.faces.new(r[1])
        for i in range(len(poly)):
            j = (i + 1) % len(poly)
            bm.faces.new((r[0][i], r[0][j], r[1][j], r[1][i]))
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        return self.add(bm, bone, mat, bevel, name=name, angle=angle)

    def loft(self, bone, mat, rings, closed=False, bevel=0.0, name=None, out=None, angle=25, caps=False):
        """liga listas de pontos vizinhas (perfil ao longo de um caminho)"""
        bm = bmesh.new()
        vs = [[bm.verts.new(p) for p in r] for r in rings]
        n = len(vs[0])
        for a, b in zip(vs, vs[1:]):
            for i in range(n if closed else n - 1):
                j = (i + 1) % n
                bm.faces.new((a[i], a[j], b[j], b[i]))
        if caps:
            bm.faces.new(vs[0])
            bm.faces.new(vs[-1])
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        if out is not None:
            bm.normal_update()
            if sum(f.normal.dot(Vector(out)) * f.calc_area() for f in bm.faces) < 0:
                bmesh.ops.reverse_faces(bm, faces=bm.faces)
        return self.add(bm, bone, mat, bevel, name=name, angle=angle)

    def tube(self, bone, mat, path, r, seg=12, name=None):
        p = [Vector(x) for x in path]
        rings = []
        for i, c in enumerate(p):
            d = (p[min(i + 1, len(p) - 1)] - p[max(i - 1, 0)]).normalized()
            u = d.cross(Vector((0, 0, 1)) if abs(d.z) < .9 else Vector((1, 0, 0))).normalized()
            w = d.cross(u)
            rings.append([c + (u * math.cos(2 * math.pi * k / seg) + w * math.sin(2 * math.pi * k / seg)) * r for k in range(seg)])
        return self.loft(bone, mat, rings, closed=True, name=name, caps=True, angle=40)

    def cushion(self, bone, mat, center, size, soft, rot=0, name=None):
        """almofada: caixa bem arredondada, inclinada em torno de x"""
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1)
        R = Matrix.Rotation(math.radians(rot), 3, "X")
        for v in bm.verts:
            v.co = Vector(center) + R @ Vector(v.co[i] * size[i] for i in range(3))
        q, self.q.bevel = self.q.bevel, self.q.round
        o = self.add(bm, bone, mat, min(soft, min(size) * .49), name=name, angle=30)
        self.q.bevel = q
        return o

    # ---- roda: eixo em X, face para fora em -X; `side` = 1 vira para a direita
    def lathe(self, prof, at, side, seg, closed=False):
        bm = bmesh.new()
        rows = []
        for k in range(seg):
            a = 2 * math.pi * k / seg
            rows.append([bm.verts.new(place(x, r, a, at, side)) for x, r in prof])
        n = len(prof)
        for k in range(seg):
            a, b = rows[k], rows[(k + 1) % seg]
            for i in range(n if closed else n - 1):
                j = (i + 1) % n
                bm.faces.new((a[i], a[j], b[j], b[i]))
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-6)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        return bm

    def tire(self, bone, mat, at, side, R, width, rim, name):
        w = width / 2
        prof = [(-w * .80, rim + .004), (-w * .86, rim + .014), (-w * .93, rim + .040), (-w * .99, rim + .075), (-w, (R + rim) / 2 + .004), (-w * .985, R - .062), (-w * .95, R - .036),
                (-w * .88, R - .018), (-w * .74, R - .0115), (-w * .40, R - .0092)]
        if self.q.n > 2:
            prof = [prof[0], prof[4], prof[6], (-w * .80, R)]
        prof = prof + [(0, prof[-1][1] + (.0006 if self.q.n < 3 else 0))] + [(-x, r) for x, r in reversed(prof)]
        self.add(self.lathe(prof, at, side, self.q.ring), bone, mat, name=name, keep=True)
        if not self.q.tread:
            return
        bm, N = bmesh.new(), self.q.pitch
        rows = [(-.83, .30, 0, .84), (-.42, .32, .5, .80), (0, .30, .15, .78), (.42, .32, .65, .80), (.83, .30, .3, .84)]     # centro, largura, defasagem, cheio
        base = R - .012
        for k in range(N):
            for c, wd, ph, fill in rows:
                a0, da = 2 * math.pi * (k + ph) / N, 2 * math.pi / N * fill / 2
                sk = .30 * da * (1 if c >= 0 else -1)          # blocos em leve V
                drop = .0075 if abs(c) > .8 else 0
                lo, md, hi = [], [], []
                for sx, sa in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                    x = (c + sx * wd / 2) * w
                    out = drop if sx * c > 0 else 0
                    a = a0 + sa * da + sx * sk
                    lo.append(bm.verts.new(place(x, base - out - .003, a, at, side)))
                    md.append(bm.verts.new(place(x, R - .0022 - out, a, at, side)))
                    hi.append(bm.verts.new(place(x - sx * .0022, R - out, a - sa * .0022 / R, at, side)))
                for A, B in ((lo, md), (md, hi)):
                    for i in range(4):
                        j = (i + 1) % 4
                        bm.faces.new((A[i], A[j], B[j], B[i]))
                bm.faces.new(hi)
            if self.q.n == 0:                                   # garras do ombro descendo pela lateral
                for sx in (-1, 1):
                    a0, da = 2 * math.pi * (k + (.25 if sx > 0 else 0)) / N, 2 * math.pi / N * .30
                    v = [[bm.verts.new(place(sx * (w * m + h), r, a0 + s * da * f, at, side)) for r, m in ((R - .024, .93), (R - .060, .985), (R - .070, .985))] for s, f, h in ((-1, 1, -.002), (-1, .75, .0032), (1, .75, .0032), (1, 1, -.002))]
                    for i in range(3):
                        for j in range(2):
                            bm.faces.new((v[i][j], v[i][j + 1], v[i + 1][j + 1], v[i + 1][j]))
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        self.outward(bm, at)
        self.add(bm, bone, mat, name=name, flat=True, weld=False)

    @staticmethod
    def outward(bm, at):
        """cada ilha virada para longe do eixo da roda"""
        at = Vector(at)
        bm.normal_update()
        seen = set()
        for f in list(bm.faces):
            if f in seen:
                continue
            isle, todo = [], [f]
            seen.add(f)
            while todo:
                g = todo.pop()
                isle.append(g)
                for e in g.edges:
                    for h in e.link_faces:
                        if h not in seen:
                            seen.add(h)
                            todo.append(h)
            c = Vector()
            for g in isle:
                c += g.calc_center_median()
            c /= len(isle)
            d = c - at
            if abs(d.x) < .13:
                d.x = 0
            if sum(g.normal.dot(d) * g.calc_area() for g in isle) < 0:
                bmesh.ops.reverse_faces(bm, faces=isle)

    # ---- fim: junta por osso e nome, faz os nos e a caixa de UV
    def finish(self, root, uv):
        nodes = {}
        for ob, _, _ in self.parts:      # o nome limpo e do osso; se uma malha o usa, o Blender troca o do osso para bonnet.002 e o jogo nao o acha
            ob.name = "part"
        for b, (parent, at) in self.bones.items():
            e = bpy.data.objects.new(b, None)
            e.empty_display_size = .05
            bpy.context.collection.objects.link(e)
            nodes[b] = e
        for b, (parent, at) in self.bones.items():
            if parent:
                nodes[b].parent = nodes[parent]
                nodes[b].location = at - self.bones[parent][1]
            else:
                nodes[b].location = at
        groups = {}
        for ob, bone, name in self.parts:
            name = name or bone
            groups.setdefault((bone, name + "_mesh" if name in self.bones else name), []).append(ob)
        out = []
        for (bone, name), obs in groups.items():
            at = self.bones[bone][1]
            for o in obs:
                me = o.data
                lay = me.uv_layers.get("UVMap") or me.uv_layers.new(name="UVMap")
                uv(o, lay)
                while len(me.uv_layers) > 1:
                    me.uv_layers.remove([l for l in me.uv_layers if l.name != "UVMap"][0])
                me.transform(Matrix.Translation(-at))
            with bpy.context.temp_override(active_object=obs[0], object=obs[0], selected_objects=obs, selected_editable_objects=obs):
                if len(obs) > 1:
                    bpy.ops.object.join()
            o = obs[0]
            o.name = o.data.name = name
            o.parent, o.location = nodes[bone], (0, 0, 0)
            out.append(o)
        wrong = [b for b, e in nodes.items() if e.name != b]
        assert not wrong, "bones renamed: %s" % wrong
        self.parts = []
        return nodes, out


def place(x, r, a, at, side):
    """ponto da roda: x ao longo do eixo (negativo = fora), r raio, a angulo"""
    k = -1 if side > 0 else 1
    return (at[0] + k * x, at[1] + k * r * math.cos(a), at[2] + r * math.sin(a))


def inset(poly, d):
    """encolhe o poligono em d (canto por esquadria)"""
    p = [Vector((float(a), float(b))) for a, b in poly]
    p = [q for i, q in enumerate(p) if (q - p[i - 1]).length > 1e-6]
    if d <= 0:
        return p
    area = sum(p[i - 1].x * q.y - q.x * p[i - 1].y for i, q in enumerate(p))
    s = 1 if area > 0 else -1
    out = []
    for i, q in enumerate(p):
        a, b = (q - p[i - 1]).normalized(), (p[(i + 1) % len(p)] - q).normalized()
        na, nb = Vector((-a.y, a.x)) * s, Vector((-b.y, b.x)) * s
        m = na + nb
        k = m.dot(na)
        out.append(q + m * (d / k) if k > .2 else q + na * d)
    return out


def tris(obs):
    n = 0
    for o in obs:
        o.data.calc_loop_triangles()
        n += len(o.data.loop_triangles)
    return n
