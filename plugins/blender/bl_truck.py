# Roda dentro do Blender: picape eletrica de chapas planas, feita por script, com a hierarquia de veiculo do GTA V (docs/studio/fivem.md).
# Uso: blender -b --factory-startup --python bl_truck.py -- '{"out": "pasta", "name": "wedge", "shots": true}'
# Sem marca, sem logotipo. +Y frente, +X direita, Z para cima, metros.
import bpy, bmesh, json, math, os, sys, time
import numpy as np
from mathutils import Vector
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bl_flames as fl
import bl_vehicle as bv

# ---------- medidas ----------
AXF, AXR, TIRE_R, TIRE_W, RIM_R, TRACK = 1.93, -1.705, .4395, .285, .262, .826
NOSE, TAILY, APEX = 2.83, -2.83, .30
SILL, GAP, THICK = .53, .0045, .012
FRONT_ARCH = [(.66, .53), (.55, .80), (.34, .99), (-.31, .99), (-.56, .79), (-.68, .53)]
REAR_ARCH = [(.68, .53), (.57, .80), (.34, 1.01), (-.34, 1.01), (-.57, .80), (-.68, .53)]
WY, WX = [-2.83, -.98, 1.17, 2.66], [.955, 1.0, .995, .935]
BOX = (-.19, 5.71, .36, 1.835)                               # retangulo da pintura: distancia ao longo da lateral (0 = ponta; negativo = canto da frente, desdobrado) e altura


def lin(x, xs, ys):
    return float(np.interp(x, xs, ys))


def crease(y): return 1.125 - .0306 * y
def half(y): return lin(y, WY, WX)
def top(y): return lin(y, [-2.83, APEX, 1.50, 2.64, 3.2], [1.336, 1.79, 1.345, 1.09, .965])
def side_x(y, z):
    c = crease(y)
    return half(y) - (.13 * (c - z) if z < c else .52 * (z - c))
def edge(y): return side_x(y, top(y))
def nose_y(x, z): return NOSE - .567 * max(0, abs(x) - .60) - .12 * (1.04 - z)
def tail_y(z): return TAILY + (1.336 - z) * .08
def tail_x(z): return side_x(tail_y(z), z)


def nose_corner(z):
    """onde a lateral encontra a frente na altura z (None = na borda do capo)"""
    y, h = 2.64, z
    for _ in range(40):
        h = top(y) if z is None else z
        y = nose_y(side_x(y, h), h)
    return y, side_x(y, h), h


def flat(poly, back=False):
    return list(reversed(poly)) if back else poly


# ---------- montagem ----------
def build(level, name):
    k = bv.Kit(level)
    q = k.q
    k.mat("paint", (.004, .004, .005), 0, .16, coat=1, gta="vehicle_paint4", layer="PRIMARY")
    k.mat("trim", (.012, .012, .013), 0, .52, gta="vehicle_generic")
    k.mat("shuts", (.006, .006, .006), 0, .75, gta="vehicle_shuts")
    k.mat("metal", (.10, .10, .11), 1, .38, gta="vehicle_mesh")
    k.mat("steel", (.42, .43, .44), 1, .30, gta="vehicle_mesh")
    k.mat("glass", (.010, .012, .014), 0, .02, alpha=.72, gta="vehicle_vehglass")
    k.mat("lens", (.03, .03, .035), 0, .04, coat=1, gta="vehicle_generic")
    k.mat("rubber", (.018, .018, .018), 0, .78, gta="vehicle_tire")
    k.mat("rim", (.035, .035, .038), .85, .33, coat=.4, gta="vehicle_mesh", layer="WHEEL")
    k.mat("caliper", (.55, .035, .008), .2, .35, coat=.6, gta="vehicle_mesh")
    k.mat("cabin", (.028, .028, .030), 0, .62, gta="vehicle_interior")
    k.mat("seat", (.16, .16, .165), 0, .70, gta="vehicle_interior")
    k.mat("screen", (.02, .05, .09), 0, .08, emit=.6, gta="vehicle_dash_emissive")
    k.mat("plate", (.55, .55, .53), 0, .45, gta="vehicle_licenseplate")
    for n, c, e, i in (("light_head_l", (1, .97, .92), 4.5, 1), ("light_head_r", (1, .97, .92), 4.5, 2), ("light_tail_l", (1, .012, .006), 3.2, 3), ("light_tail_r", (1, .012, .006), 3.2, 4),
                       ("light_ind_lf", (1, .28, .01), 1.2, 5), ("light_ind_rf", (1, .28, .01), 1.2, 6), ("light_ind_lr", (1, .28, .01), 1.2, 7), ("light_ind_rr", (1, .28, .01), 1.2, 8),
                       ("light_brake_l", (1, .02, .008), 1.6, 9), ("light_brake_r", (1, .02, .008), 1.6, 10), ("light_brake_m", (1, .02, .008), 1.6, 11), ("light_rev_l", (.9, .92, 1), .8, 12), ("light_rev_r", (.9, .92, 1), .8, 13)):
        k.mat(n, c, 0, .2, emit=e, gta="vehicle_lightsemissive", light_id=i)
    bones(k)
    body(k)
    fronts(k)
    rear(k)
    under(k)
    wheels(k)
    if q.inside:
        cabin(k)
    nodes, obs = k.finish("chassis", uv_of)
    return k, nodes, obs


def bones(k):
    b = k.bone
    b("chassis", None, (0, 0, 0))
    for s, t in ((-1, "l"), (1, "r")):
        for y, e in ((AXF, "f"), (AXR, "r")):
            at = (s * TRACK, y, TIRE_R)
            b("suspension_" + t + e, "chassis", (s * .50, y, TIRE_R))
            b("hub_" + t + e, "chassis", (s * .70, y, TIRE_R))
            b("wheel_" + t + e, "chassis", at)
    for s, t, w in ((-1, "dside", "l"), (1, "pside", "r")):
        b("door_%s_f" % t, "chassis", (s * .96, 1.15, .85))
        b("door_%s_r" % t, "chassis", (s * .97, .08, .85))
        b("window_%sf" % w, "door_%s_f" % t, (s * .84, .60, 1.36))
        b("window_%sr" % w, "door_%s_r" % t, (s * .84, -.42, 1.40))
        b("handle_%s_f" % t, "door_%s_f" % t, (s * .985, .16, 1.0))
        b("handle_%s_r" % t, "door_%s_r" % t, (s * .985, -.88, 1.0))
        b("headlight_" + w, "chassis", (s * .72, 2.70, .72))
        b("taillight_" + w, "chassis", (s * .80, -2.83, 1.28))
        b("indicator_%sf" % w, "chassis", (s * .86, 2.64, .72))
        b("indicator_%sr" % w, "chassis", (s * .90, -2.80, 1.28))
        b("brakelight_" + w, "chassis", (s * .55, -2.83, 1.28))
        b("reversinglight_" + w, "chassis", (s * .62, -2.80, .60))
        b("seat_%s_f" % t, "chassis", (s * .40, .28, .80))
        b("seat_%s_r" % t, "chassis", (s * .40, -.62, .84))
    b("bonnet", "chassis", (0, 1.49, 1.34))
    b("boot", "chassis", (0, -2.77, .73))
    b("windscreen", "chassis", (0, .92, 1.56))
    b("windscreen_r", "chassis", (0, -.35, 1.68))
    b("bumper_f", "chassis", (0, 2.72, .55))
    b("bumper_r", "chassis", (0, -2.75, .56))
    b("steeringwheel", "chassis", (-.40, .83, 1.04))
    b("brakelight_m", "chassis", (0, -2.83, 1.28))
    b("engine", "chassis", (0, 1.9, .85))
    b("petroltank", "chassis", (0, 0, .45))
    b("platelight", "chassis", (0, -2.80, .70))
    b("interiorlight", "chassis", (0, .1, 1.60))
    b("overheat", "chassis", (0, 2.3, 1.0))


# linha de cima do vidro lateral e juntas da porta
def rail(y): return top(y) - .085
DF, DM, DR = 1.17, .09, -.98                              # frente da porta da frente, entre portas, fim da de tras


def body(k):
    q = k.q
    for s in (-1, 1):
        d, w = ("dside", "l") if s < 0 else ("pside", "r")
        fn = lambda y, z, s=s: Vector((s * side_x(y, z), y, z))
        dfn = lambda y, z, s=s: Vector((s * (side_x(y, z) - .035), y, z))
        out = (s, 0, .3)
        cr = [((0, crease(0)), (.0306, 1))]
        fold = cr + [((DF, 0), (1, 0)), ((DR, 0), (1, 0))]
        c1, c2, c3, c4 = nose_corner(.76), nose_corner(1.0), nose_corner(crease(2.64)), nose_corner(None)
        af = [(AXF + a, z) for a, z in FRONT_ARCH]
        ar = [(AXR + a, z) for a, z in REAR_ARCH]
        # para-lama da frente: da frente ao comeco da porta, por cima do arco, subindo ate a borda do capo
        f0 = AXF + .55 + .11 * (.80 - .76) / .27
        fender = [(f0, .76), (c1[0], .76), (c3[0], crease(c3[0])), (c4[0], c4[2]), (1.50, top(1.50)), (1.33, rail(1.33) + .085), (1.33, rail(1.33)), (1.40, crease(1.40) + .012), (DF, crease(DF) + .012), (DF, SILL), af[5], af[4], af[3], af[2], af[1]]
        k.sheet("chassis", "paint", [fender], fn, out, fold, GAP, THICK, name="chassis_body")
        # portas: chapa grossa com o lado de dentro forrado
        for bone, y0, y1 in (("door_%s_f" % d, DF, DM), ("door_%s_r" % d, DM, DR)):
            k.sheet(bone, ["paint", "cabin"], [[(y0, SILL), (y0, crease(y0) + .010), (y1, crease(y1) + .010), (y1, SILL)]], fn, out, cr, GAP, .055 if q.n < 3 else THICK, inner=1, name=bone)
            if q.small:                                      # botao de abrir, no alto da porta
                y = y1 + .07
                k.box(bone, "trim", (s * (side_x(y, crease(y) - .030) + .0005), y, crease(y) - .030), (.004, .085, .020), .0015, name=bone)
        # vidros das portas, com moldura preta atras
        wf = [(1.385, crease(1.385) + .016), (1.31, rail(1.31)), (APEX, rail(APEX)), (DM + .012, rail(DM)), (DM + .012, crease(DM) + .016)]
        wr = [(DM - .012, crease(DM) + .016), (DM - .012, rail(DM)), (-.70, rail(-.70)), (DR + .02, crease(DR) + .016)]
        gfn = lambda y, z, s=s: Vector((s * (side_x(y, z) - .004), y, z))
        k.sheet("window_%sf" % w, "glass", [wf], gfn, out, [((APEX, 0), (1, 0)), ((DF, 0), (1, 0))], .005, .005, .001, name="window_%sf" % w)
        k.sheet("window_%sr" % w, "glass", [wr], gfn, out, [], .005, .005, .001, name="window_%sr" % w)
        # batente do teto: do para-brisa ate a vela
        bar = [(1.33, rail(1.33)), (1.33, top(1.33)), (APEX, top(APEX)), (-.70, top(-.70)), (-.70, rail(-.70)), (APEX, rail(APEX))]
        k.sheet("chassis", ["paint", "shuts"], [bar], fn, out, [((APEX, 0), (1, 0)), ((DF, 0), (1, 0))], GAP, .035, .003, inner=1, name="chassis_body")
        # painel de tras com a vela, dobrado para dentro no topo da cacamba
        b0 = tail_y(.72)
        a0 = AXR - .57 - .11 * (.80 - .72) / .27
        quarter = [(DR, SILL), (DR, crease(DR) + .012), (-.70, rail(-.70)), (-.70, top(-.70)), (-1.06, top(-1.06)), (tail_y(1.336), top(-2.83)), (tail_y(crease(-2.8)), crease(-2.8)), (b0, .72), (a0, .72), ar[4], ar[3], ar[2], ar[1], ar[0]]
        k.sheet("chassis", "paint", [quarter], fn, out, fold, GAP, THICK, name="chassis_body")
        lip = lambda x, y, s=s: Vector((s * x, y, top(y)))
        k.sheet("chassis", "paint", [[(edge(-1.06) - .002, -1.06), (edge(-2.825) - .002, -2.825), (edge(-2.825) - .075, -2.825), (edge(-1.06) - .075, -1.06)]], lip, (0, 0, 1), (), .002, .03, .002, name="chassis_body")
        # fundo preto das juntas
        if q.n < 4:
            strips = [([(DF, SILL), (DF, crease(DF))], .05), ([(DR, SILL), (DR, crease(DR)), (-.70, rail(-.70))], .05), ([(DM, SILL), (DM, rail(DM))], .06),
                      ([(1.40, crease(1.40)), (DR, crease(DR))], .035), ([(1.33, rail(1.33)), (APEX, rail(APEX)), (-.70, rail(-.70))], .03)]
            for path, wd in strips:
                off = .062 if path[0][1] < .6 or wd == .035 else .022
                sf = lambda y, z, s=s, off=off: Vector((s * (side_x(y, z) - off), y, z))
                for a, b in zip(path, path[1:]):
                    v = Vector((b[0] - a[0], b[1] - a[1])).normalized()
                    n = Vector((-v.y, v.x)) * wd
                    a, b = Vector(a) - v * .01, Vector(b) + v * .01
                    k.sheet("chassis", "shuts", [[tuple(a - n), tuple(b - n), tuple(b + n), tuple(a + n)]], sf, out, [((DF, 0), (1, 0)), ((APEX, 0), (1, 0))], 0, .006, 0, name="chassis_shuts")
        # arcos: moldura facetada que sai da chapa e vira para dentro
        for arch, ax in ((FRONT_ARCH, AXF), (REAR_ARCH, AXR)):
            pts = [Vector((ax + a, z)) for a, z in arch]
            pts[0], pts[-1] = pts[0] + (pts[0] - pts[1]) * .30, pts[-1] + (pts[-1] - pts[-2]) * .30
            rings = []
            for i, p in enumerate(pts):
                a = (p - pts[i - 1]).normalized() if i else (pts[1] - p).normalized()
                b = (pts[i + 1] - p).normalized() if i + 1 < len(pts) else a
                na, nb = Vector((a.y, -a.x)), Vector((b.y, -b.x))
                m = (na + nb)
                m = m / m.dot(na)
                if m.dot(Vector((ax, .40)) - p) < 0:
                    m = -m
                prof = [(-.004, -.012), (-.004, .024), (.010, .040), (.040, .046), (.056, .038), (.056, -.30)]
                rings.append([(s * (side_x(p.x, max(p.y, .46)) + h), p.x + m.x * t, p.y + m.y * t) for t, h in prof])
            k.loft("chassis", "trim", rings, bevel=.004, out=None, name="chassis_trim", angle=12)
            # caixa de roda
            n = q.ring // 4
            pr = [(ax + .60 * math.cos(math.pi * (1.06 * i / n - .03)), .42 + .57 * math.sin(math.pi * (1.06 * i / n - .03))) for i in range(n + 1)]
            k.loft("chassis", "shuts", [[(s * x, y, min(z, .985)) for x in (.40, .925)] for y, z in pr], name="chassis_shuts")
            k.prism("chassis", "shuts", pr, 0, s * .395, s * .405, 0, name="chassis_shuts")
        # soleira
        y0, y1 = AXF - .74, AXR + .74
        prof = lambda y: [(side_x(y, SILL) - .03, SILL + .002), (side_x(y, SILL) + .012, SILL - .004), (side_x(y, SILL) + .034, .49), (side_x(y, SILL) + .030, .40), (side_x(y, SILL) - .03, .345), (side_x(y, SILL) - .20, .335), (side_x(y, SILL) - .20, SILL)]
        k.loft("chassis", "trim", [[(s * a, y, b) for a, b in prof(y)] for y in (y0, .2, y1)], closed=True, bevel=.005, caps=True, name="chassis_trim")
        # espelho: lamina facetada numa haste curta
        y, z = 1.10, 1.185
        x = side_x(y, z)
        if q.n < 4:
            k.prism("door_%s_f" % d, "trim", [(s * (x - .02), y + .03), (s * (x + .09), y + .012), (s * (x + .09), y - .016), (s * (x - .02), y - .03)], 2, z - .012, z + .010, .003, name="door_%s_f" % d)
            X0, X1 = x + .062, x + .255
            rg = [[(s * X0, y + .075, z - .020), (s * X0, y - .045, z - .038), (s * X0, y - .045, z + .082), (s * X0, y + .050, z + .060)], [(s * (X0 + .12), y + .080, z - .030), (s * (X0 + .12), y - .050, z - .046), (s * (X0 + .12), y - .050, z + .100), (s * (X0 + .12), y + .045, z + .078)],
                  [(s * X1, y + .012, z - .012), (s * X1, y - .050, z - .022), (s * X1, y - .050, z + .072), (s * X1, y - .002, z + .060)]]
            k.loft("door_%s_f" % d, "trim", rg, closed=True, caps=True, bevel=.006, name="door_%s_f" % d)
            k.prism("door_%s_f" % d, "steel", [(s * (X0 + .010), z - .026), (s * (X0 + .118), z - .036), (s * (X1 - .010), z - .012), (s * (X1 - .010), z + .062), (s * (X0 + .118), z + .088), (s * (X0 + .010), z + .072)], 1, y - .0522, y - .0500, 0, name="door_%s_f" % d)
    roof(k)


def roof(k):
    q = k.q
    up = lambda x, y: Vector((x, y, top(y)))
    dn = lambda h: (lambda x, y: Vector((x, y, top(y) - h)))
    e = lambda y, g=.0: edge(y) - g
    cy, cx, cz = nose_corner(None)
    yf = lambda x: nose_front(x)
    hood = [(-cx, cy), (-.60, yf(.60)), (.60, yf(.60)), (cx, cy), (e(1.50), 1.50), (-e(1.50), 1.50)]
    k.sheet("bonnet", ["paint", "shuts"], [hood], up, (0, 0, 1), [], GAP, .018, .003, inner=1, name="bonnet")
    if q.n < 3:                                              # nervura de dentro do capo e porta-malas da frente
        k.box("bonnet", "shuts", (0, 2.05, top(2.05) - .045), (1.1, .9, .02), .004, rot=("X", -12.6), name="bonnet")
        k.prism("chassis", "shuts", [(1.55, .80), (2.55, .72), (2.55, .98), (1.55, 1.18)], 0, -.55, .55, .01, name="chassis_shuts")
    k.sheet("windscreen", "glass", [[(-e(1.49, .004), 1.49), (e(1.49, .004), 1.49), (e(.33, .004), .33), (-e(.33, .004), .33)]], dn(.003), (0, 0, 1), [], .006, .006, .0015, name="windscreen")
    k.sheet("windscreen_r", "glass", [[(-e(.27, .004), .27), (e(.27, .004), .27), (e(-1.02, .004), -1.02), (-e(-1.02, .004), -1.02)]], dn(.003), (0, 0, 1), [], .006, .006, .0015, name="windscreen_r")
    # travessa preta no vinco do teto e no fim do vidro, e moldura por baixo do vidro
    k.loft("chassis", "trim", [[(s * e(.30, .006), .33, top(.33) - .010), (s * e(.30, .006), .30, top(.30) - .002), (s * e(.30, .006), .27, top(.27) - .010), (s * e(.30, .006), .27, top(.27) - .05), (s * e(.30, .006), .33, top(.33) - .05)] for s in (-1, 1)], closed=True, caps=True, bevel=.002, name="chassis_trim")
    k.sheet("chassis", "shuts", [[(-e(1.62, .02), 1.62), (e(1.62, .02), 1.62), (e(1.40, .02), 1.40), (-e(1.40, .02), 1.40)]], dn(.026), (0, 0, 1), [((0, 1.5), (0, 1))], 0, .02, .002, name="chassis_shuts")
    if q.small:                                              # limpador unico, grande, ao longo da coluna
        a, b = Vector((-e(1.44, .10), 1.44, top(1.44) + .016)), Vector((-e(.52, .075), .52, top(.52) + .014))
        k.tube("chassis", "trim", [a, a.lerp(b, .5) + Vector((0, 0, .006)), b], .006, 8, name="chassis_trim")
        k.tube("chassis", "rubber", [a.lerp(b, .08) - Vector((0, 0, .010)), b.lerp(a, .02) - Vector((0, 0, .008))], .0045, 6, name="chassis_trim")
        k.box("chassis", "trim", (a.x + .01, 1.465, a.z - .012), (.07, .05, .022), .006, name="chassis_trim")
    # cobertura da cacamba em laminas, 2 cm abaixo das velas
    y0, y1 = -1.03, -2.74
    n = (38, 38, 19, 1, 1)[q.n]
    for i in range(n):
        a, b = y0 + (y1 - y0) * i / n, y0 + (y1 - y0) * (i + 1) / n
        g = .004 if n > 1 else 0
        k.sheet("chassis", "metal", [[(-e(a, .079), a - g), (e(a, .079), a - g), (e(b, .079), b + g), (-e(b, .079), b + g)]], dn(.020), (0, 0, 1), [], 0, .010, .003 if q.n < 2 else 0, name="chassis_bed")
    k.sheet("chassis", "shuts", [[(-e(y0, .06), y0 + .03), (e(y0, .06), y0 + .03), (e(y1, .06), y1 - .06), (-e(y1, .06), y1 - .06)]], dn(.036), (0, 0, 1), [], 0, .008, 0, name="chassis_shuts")


def nose_front(x):
    y = 2.7
    for _ in range(40):
        y = nose_y(x, top(y))
    return y


def fronts(k):
    q = k.q
    f = lambda d=0.0: (lambda x, z: Vector((x, nose_y(x, z) - d, z)))
    cuts = [((-.60, 0), (1, 0)), ((.60, 0), (1, 0))]
    cx = lambda z, g=.0: nose_corner(z)[1] - g
    ft = lambda x: top(nose_front(x)) - .010
    ce = nose_corner(None)
    # barra de luz de ponta a ponta, partida ao meio para os dois lados do jogo
    for s, t in ((-1, "l"), (1, "r")):
        bar = [(0, ft(0) - .030), (0, ft(0) - .005), (s * .60, ft(.60) - .005), (s * (ce[1] - .012), ce[2] - .020), (s * (ce[1] - .008), ce[2] - .045), (s * .60, ft(.60) - .030)]
        k.sheet("chassis", "light_head_" + t, [bar], f(.006), (0, 1, 0), cuts, .001, .008, .001, name="lights")
    band = [(-cx(1.0, .004), 1.0), (-ce[1] + .004, ce[2] - .004), (-.60, ft(.60)), (.60, ft(.60)), (ce[1] - .004, ce[2] - .004), (cx(1.0, .004), 1.0)]
    k.sheet("chassis", "lens", [band], f(.016), (0, 1, 0), cuts, 0, .012, 0, name="chassis_trim")
    zt = ft(0) - .036
    ztc = ce[2] - .052
    panel = [(-cx(.765, .014), .765), (-cx(ztc, .010), ztc), (-.60, ft(.60) - .036), (.60, ft(.60) - .036), (cx(ztc, .010), ztc), (cx(.765, .014), .765)]
    k.sheet("chassis", "paint", [panel], f(), (0, 1, 0), cuts, .004, THICK, .003, name="chassis_body")
    # fenda dos farois
    slot = [(-cx(.70, .02), .672), (-cx(.76, .02), .772), (cx(.76, .02), .772), (cx(.70, .02), .672)]
    k.sheet("chassis", "lens", [slot], f(.060), (0, 1, 0), cuts, 0, .01, 0, name="chassis_trim")
    for s, t in ((-1, "l"), (1, "r")):
        for i in range(4):
            x = s * (.455 + i * .088)
            y = nose_y(x, .72) - .050
            if q.n < 4:
                k.box("chassis", "metal", (x, y, .720), (.076, .03, .062), .004, name="chassis_trim")
                k.box("chassis", "light_head_" + t, (x, y + .0155, .720), (.058, .004, .034), .002, name="lights")
        x = s * .845
        k.box("chassis", "light_ind_%sf" % t, (x, nose_y(x, .72) - .046, .72), (.045, .02, .030), .002, rot=("Z", -s * 29.5), name="lights")
    # para-choque: degraus para dentro e para baixo, com as pontas dobrando ate o arco
    rows = [(.672, .000), (.655, -.012), (.560, -.008), (.548, .028), (.455, .030), (.440, .002), (.375, .030), (.350, .12)]
    xs = [-1, -.60, .60, 1]
    rings = []
    for z, d in rows:
        yc, xc, _ = nose_corner(max(z, .45))
        ya = AXF + .70
        rings.append([(-xc + .02, ya, z), (-xc + min(d, .03), yc - .01 - max(0, d - .03), z)] + [(x, nose_y(x, z) - d, z) for x in (-.60, .60)] + [(xc - min(d, .03), yc - .01 - max(0, d - .03), z), (xc - .02, ya, z)])
    k.loft("bumper_f", "trim", rings, bevel=.005, out=(0, 1, -.1), name="bumper_f", angle=14)
    for s in (-1, 1):                                        # canto preto entre o para-choque e o arco
        fn = lambda y, z, s=s: Vector((s * (side_x(y, z) - .004), y, z))
        c0, c1 = nose_corner(.665), nose_corner(.757)
        k.sheet("bumper_f", "trim", [[(AXF + .60, .668), (c0[0] - .004, .668), (c1[0] - .004, .757), (AXF + .565, .757)]], fn, (s, 0, 0), [], 0, .02, .003, name="bumper_f")
    if q.n < 3:
        k.box("bumper_f", "shuts", (0, nose_y(0, .5) - .035, .502), (1.05, .02, .070), .004, name="bumper_f")     # tomada de ar
        for i in range(-6, 7):
            k.box("bumper_f", "trim", (i * .078, nose_y(0, .5) - .026, .502), (.012, .022, .066), .002, name="bumper_f")
        for s in (-1, 1):                                    # ganchos
            k.box("bumper_f", "metal", (s * .44, nose_y(0, .41) - .005, .405), (.035, .09, .05), .008, name="bumper_f")
        k.box("bumper_f", "plate", (0, nose_y(0, .61) + .016, .607), (.305, .006, .100), .002, name="bumper_f")


def rear(k):
    q = k.q
    f = lambda d=0.0: (lambda x, z: Vector((x, tail_y(z) + d, z)))
    X = lambda z, g=.0: tail_x(z) - g
    # filete de cima, barra de luz, tampa
    k.sheet("boot", "paint", [[(-X(1.318, .002), 1.318), (-X(1.334, .002), 1.334), (X(1.334, .002), 1.334), (X(1.318, .002), 1.318)]], f(), (0, -1, 0), [], .001, .055, .002, name="boot")
    segs = [("light_ind_lr", -1, .885), ("light_tail_l", .885, .60), ("light_brake_l", .60, .20), ("light_brake_m", .20, -.20), ("light_brake_r", -.20, -.60), ("light_tail_r", -.60, -.885), ("light_ind_rr", -.885, 1)]
    for m, a, b in segs:
        lo = lambda x, z: -X(z, .012) if x == -1 and m.endswith("lr") else X(z, .012) if x == 1 else -x
        P = [(lo(a, 1.268), 1.268), (lo(a, 1.312), 1.312), (lo(b, 1.312), 1.312), (lo(b, 1.268), 1.268)]
        k.sheet("boot", m, [P], f(.004), (0, -1, 0), [], .0012, .010, .0012, name="boot_lights")
    k.sheet("boot", "lens", [[(-X(1.262, .012), 1.262), (-X(1.318, .012), 1.318), (X(1.318, .012), 1.318), (X(1.262, .012), 1.262)]], f(.013), (0, -1, 0), [], 0, .04, 0, name="boot")
    gate = [(-X(.725, .014), .725), (-X(crease(-2.8), .014), crease(-2.8)), (-X(1.262, .014), 1.262), (X(1.262, .014), 1.262), (X(crease(-2.8), .014), crease(-2.8)), (X(.725, .014), .725)]
    k.sheet("boot", ["paint", "shuts"], [gate], f(), (0, -1, 0), [], .003, .045, .003, inner=1, name="boot")
    if q.n < 3:
        for s in (-1, 1):                                    # fundo preto do canto
            k.sheet("chassis", "shuts", [[(s * (X(.72) - .10), .72), (s * (X(.72) - .014), .72), (s * (X(1.21) - .014), 1.21), (s * (X(1.33) - .014), 1.33), (s * (X(1.33) - .10), 1.33)]], f(.052), (0, -1, 0), [], 0, .01, 0, name="chassis_shuts")
    # para-choque de tras com degrau, placa e engate
    rows = [(.720, .012), (.706, -.030), (.640, -.040), (.620, -.012), (.560, -.004), (.470, .012), (.450, .06), (.440, .16)]
    ya = AXR - .72
    rings = []
    for z, d in rows:
        x = side_x(-2.7, max(z, .5))
        rings.append([(-x + .012, ya, z), (-x + .004 + max(0, d) * .6, tail_y(z) + .09 + d, z), (-x + .16, tail_y(z) + d, z), (x - .16, tail_y(z) + d, z), (x - .004 - max(0, d) * .6, tail_y(z) + .09 + d, z), (x - .012, ya, z)])
    k.loft("bumper_r", "trim", rings, bevel=.005, out=(0, -1, 0), name="bumper_r", angle=14)
    if q.n < 4:
        y = tail_y(.58)
        k.box("bumper_r", "shuts", (0, y - .008, .570), (.40, .02, .125), .004, name="bumper_r")
        k.box("bumper_r", "plate", (0, y - .020, .570), (.305, .006, .100), .002, name="bumper_r")
        for s, t in ((-1, "l"), (1, "r")):
            k.box("bumper_r", "light_rev_" + t, (s * .62, tail_y(.59) - .008, .590), (.20, .02, .030), .003, name="lights_r")
    if q.n < 3:
        k.box("bumper_r", "metal", (0, tail_y(.42) + .06, .430), (.09, .14, .09), .008, name="bumper_r")
        k.box("bumper_r", "shuts", (0, tail_y(.42) - .008, .430), (.055, .012, .055), .002, name="bumper_r")
        for i in range(-9, 10):                              # ranhuras do degrau
            if abs(i) > 2:
                k.box("bumper_r", "shuts", (i * .075, tail_y(.7) - .005, .7155), (.045, .035, .008), .002, name="bumper_r")


def under(k):
    q = k.q
    k.prism("chassis", "shuts", [(AXF - .72, .335), (AXF - .72, .50), (AXR + .72, .50), (AXR + .72, .335)], 0, -.80, .80, .015, name="chassis_under")
    k.prism("chassis", "shuts", [(AXF - .75, .40), (2.60, .43), (2.60, .70), (AXF - .75, .70)], 0, -.42, .42, .01, name="chassis_under")
    k.prism("chassis", "shuts", [(-2.66, .52), (AXR + .75, .40), (AXR + .75, .80), (-2.66, .80)], 0, -.42, .42, .01, name="chassis_under")
    if q.n > 2:
        return
    for s, t in ((-1, "l"), (1, "r")):
        for y, e, d in ((AXF, "f", 1), (AXR, "r", -1)):
            b = "suspension_" + t + e
            k.tube(b, "metal", [(s * .36, y, TIRE_R), (s * .70, y, TIRE_R)], .024, 12, name=b)
            for o in (-.17, .17):
                k.tube(b, "metal", [(s * .38, y + o, .36), (s * .69, y, .33)], .020, 10, name=b)
            k.tube(b, "metal", [(s * .42, y + .10, .74), (s * .68, y, .57)], .018, 10, name=b)
            k.tube(b, "trim", [(s * .56, y - .07, .38), (s * .50, y - .07, .82)], .046, 16, name=b)
            h = "hub_" + t + e
            k.box(h, "metal", (s * .705, y, TIRE_R), (.05, .11, .26), .012, name=h)
            # pinca em arco, no lado de tras (frente) ou da frente (tras) do disco
            rg = []
            for i in range(7):
                a = math.radians(-32 + 64 * i / 6) + (math.pi if d > 0 else 0)
                rg.append([bv.place(x, r, a, (s * TRACK, y, TIRE_R), s) for x, r in ((-.036, .105), (-.036, .196), (.034, .196), (.034, .105))])
            k.loft(h, "caliper", rg, closed=True, caps=True, bevel=.006, name=h + "_caliper", angle=40)


def wheels(k):
    q = k.q
    for s, t in ((-1, "l"), (1, "r")):
        for y, e in ((AXF, "f"), (AXR, "r")):
            b, at = "wheel_" + t + e, (s * TRACK, y, TIRE_R)
            k.tire(b, "rubber", at, s, TIRE_R, TIRE_W, RIM_R, b + "_tire")
            w = TIRE_W / 2
            barrel = [(-w * .84, RIM_R + .006), (-w * .90, RIM_R + .004), (-w * .90, RIM_R - .008), (-w * .84, RIM_R - .018), (-w * .50, RIM_R - .030), (.02, RIM_R - .036), (w * .70, RIM_R - .020), (w * .86, RIM_R + .004)]
            if q.n > 2:
                k.add(k.lathe([(-w * .70, .001), (-w * .70, RIM_R - .02), (-w * .90, RIM_R + .004)], at, s, q.ring), b, "rim", name=b + "_rim", angle=30)
                continue
            k.add(k.lathe(barrel, at, s, q.ring), b, "rim", name=b + "_rim", angle=35)
            spokes(k, b, at, s)
            disc = [(-.014, .078), (-.014, .178), (-.003, .178), (-.003, .110), (.003, .110), (.003, .178), (.014, .178), (.014, .078)]
            k.add(k.lathe(disc, at, s, q.ring), b, "steel", name=b + "_disc", angle=30)
            k.add(k.lathe([(-.060, .001), (-.060, .070), (-.052, .080), (-.012, .084), (.02, .084)], at, s, q.ring // 2), b, "metal", name=b + "_disc", angle=30)
            if q.n == 0:                                     # furos do disco
                for i in range(40):
                    a = 2 * math.pi * i / 40
                    r = (.105, .130, .155)[i % 3]
                    bm = k.lathe([(0, .0001), (0, .0042)], (0, 0, 0), s, 6)
                    c = Vector(bv.place(-.0145, r, a, at, s))
                    for v in bm.verts:
                        v.co += c
                    k.add(bm, b, "shuts", name=b + "_disc", flat=True)


def spokes(k, b, at, s):
    """sete pas facetadas, com nervura no meio, e tampa do cubo de sete lados"""
    q, w, N = k.q, TIRE_W / 2, 7
    for i in range(N):
        c = 2 * math.pi * i / N + math.pi / 2
        bm = bmesh.new()
        P = lambda x, r, o: bm.verts.new(bv.place(x, math.hypot(r, o), c + math.atan2(o, r), at, s))
        xo, xi = -w * .88, -w * .52
        face = [[P(-w * .60, .040, -.022), P(-w * .66, .040, 0), P(-w * .60, .040, .022)], [P(-w * .72, .135, -.030), P(-w * .84, .135, 0), P(-w * .72, .135, .030)],
                [P(xo + .010, .222, -.058), P(xo - .001, .222, 0), P(xo + .010, .222, .058)], [P(xo + .010, RIM_R - .009, -.066), P(xo + .003, RIM_R - .006, 0), P(xo + .010, RIM_R - .009, .066)]]
        back = [[P(xi, .040, -.018), P(xi, .040, .018)], [P(xi - .004, .135, -.022), P(xi - .004, .135, .022)], [P(xi - .010, .222, -.046), P(xi - .010, .222, .046)], [P(xi - .010, RIM_R - .026, -.052), P(xi - .010, RIM_R - .026, .052)]]
        for a, d in zip(face, face[1:]):
            for j in range(2):
                bm.faces.new((a[j], a[j + 1], d[j + 1], d[j]))
        for a, d, A, D in zip(face, face[1:], back, back[1:]):
            bm.faces.new((a[0], d[0], D[0], A[0]))
            bm.faces.new((a[2], d[2], D[1], A[1]))
            bm.faces.new((A[0], A[1], D[1], D[0]))
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        k.outward(bm, (at[0] - s * .03, at[1], at[2]))
        k.add(bm, b, "rim", bevel=.0025, name=b + "_rim", angle=12)
        if q.small:                                          # inserto usinado no fundo do vao
            a = c + math.pi / N
            bm = bmesh.new()
            v = [bm.verts.new(bv.place(x, r, a + o, at, s)) for x, r, o in ((-w * .86, .242, -.16), (-w * .86, .242, .16), (-w * .80, .205, .10), (-w * .80, .205, -.10))]
            bm.faces.new(v)
            bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
            k.outward(bm, at)
            k.add(bm, b, "steel", solid=.004, bevel=.001, name=b + "_rim")
    hub = [(-w * .74, .0001), (-w * .74, .030), (-w * .70, .046), (-w * .55, .056), (-w * .30, .058)]
    k.add(k.lathe(hub, at, s, 7 if q.n < 3 else 5), b, "rim", bevel=.002, name=b + "_rim", angle=15)
    if q.small:
        for i in range(6):
            a = 2 * math.pi * i / 6
            bm = k.lathe([(-w * .60, .0001), (-w * .60, .009), (-w * .40, .010)], (0, 0, 0), s, 6)
            c = Vector(bv.place(0, .068, a, at, s))
            for v in bm.verts:
                v.co += c
            k.add(bm, b, "steel", name=b + "_rim", flat=True)


def cabin(k):
    q = k.q
    C = "chassis"
    k.box(C, "cabin", (0, .16, .515), (1.66, 2.35, .03), .004, name="interior")
    k.prism(C, "cabin", [(-1.02, .52), (-1.08, 1.12), (-1.02, 1.12), (-.96, .52)], 0, -.80, .80, .004, name="interior")
    k.prism(C, "cabin", [(-1.08, 1.12), (-1.10, 1.52), (-1.04, 1.52), (-1.02, 1.12)], 0, -.64, .64, .004, name="interior")
    k.prism(C, "cabin", [(1.34, .52), (1.34, 1.06), (1.46, 1.27), (1.60, 1.28), (1.60, .52)], 0, -.84, .84, .004, name="interior")
    k.prism(C, "cabin", [(.98, 1.045), (1.00, 1.085), (1.44, 1.265), (1.44, 1.03), (1.05, .97)], 0, -.80, .80, .010, name="interior")          # painel: laje inclinada
    if q.n > 2:
        for s in (-1, 1):
            k.box(C, "seat", (s * .40, .20, .95), (.50, .35, .75), 0, name="interior")
        return
    k.prism(C, "seat", [(.975, 1.015), (.985, 1.042), (1.10, 1.085), (1.10, 1.045)], 0, -.80, .80, .004, name="interior")
    k.box(C, "screen", (0, .965, 1.10), (.40, .012, .25), .004, rot=("X", 14), name="interior")
    k.box(C, "trim", (0, .975, 1.099), (.415, .016, .265), .005, rot=("X", 14), name="interior")
    k.prism(C, "cabin", [(-.10, .53), (.98, .53), (.98, .80), (.55, .86), (-.10, .86)], 0, -.13, .13, .02, name="interior")                         # console
    k.cushion(C, "seat", (0, .10, .875), (.24, .36, .06), .02, name="interior")
    # volante quase retangular
    n = 40
    c = Vector((-.40, .83, 1.04))
    ux, uz = Vector((1, 0, 0)), Vector((0, .42, .91)).normalized()
    ring = []
    for i in range(n):
        a = 2 * math.pi * i / n
        r = 1 / (abs(math.cos(a) / .185) ** 3.2 + abs(math.sin(a) / .135) ** 3.2) ** (1 / 3.2)
        ring.append(c + ux * r * math.cos(a) + uz * r * math.sin(a))
    ring += ring[:2]
    k.tube("steeringwheel", "cabin", ring, .015, 10 if q.n else 14, name="steeringwheel")
    ax = ux.cross(uz)
    k.cushion("steeringwheel", "cabin", c + ax * .012, (.13, .05, .11), .02, rot=-25, name="steeringwheel")
    for s in (-1, 1):
        k.tube("steeringwheel", "cabin", [c + ax * .01, c + ux * s * .178], .012, 8, name="steeringwheel")
    k.tube(C, "cabin", [c, c - Vector((0, -.25, .09))], .032, 12, name="interior")
    def seat(x, y, z, w, back, name="interior"):
        k.cushion(C, "seat", (x, y, z), (w * .62, .52, .13), .045, 5)
        for s in (-1, 1):
            k.cushion(C, "seat", (x + s * w * .40, y - .01, z + .022), (w * .22, .50, .15), .05, 5)
        a = 16
        up, fw = Vector((0, -math.sin(math.radians(a)), math.cos(math.radians(a)))), Vector((0, math.cos(math.radians(a)), math.sin(math.radians(a))))
        o = Vector((x, y - .25, z + .02))
        k.cushion(C, "seat", o + up * back * .5, (w * .62, .12, back), .045, a)
        for s in (-1, 1):
            k.cushion(C, "seat", o + up * back * .47 + fw * .03 + Vector((s * w * .40, 0, 0)), (w * .22, .15, back * .92), .05, a)
        k.cushion(C, "seat", o + up * (back + .115) + fw * .01, (.27, .10, .17), .045, a)
        for s in (-1, 1):
            k.tube(C, "metal", [o + up * (back - .04) + Vector((s * .055, 0, 0)), o + up * (back + .08) + Vector((s * .055, 0, 0))], .007, 8, name="interior")
    for s in (-1, 1):
        seat(s * .40, .28, .80, .54, .60)
        k.box(C, "trim", (s * .40, .28, .66), (.44, .46, .20), .02, name="interior")
        seat(s * .42, -.60, .82, .58, .56)
        k.box(C, "cabin", (s * .42, -.62, .66), (.60, .48, .22), .02, name="interior")
        for bone, y0, y1 in (("door_dside_f" if s < 0 else "door_pside_f", DF - .10, DM + .06), ("door_dside_r" if s < 0 else "door_pside_r", DM - .06, DR + .10)):
            x = side_x((y0 + y1) / 2, .85) - .085
            k.box(bone, "seat", (s * x, (y0 + y1) / 2, .885), (.06, abs(y0 - y1), .05), .015, name=bone)      # apoio de braco
            k.box(bone, "cabin", (s * x, (y0 + y1) / 2, .66), (.05, abs(y0 - y1) * .7, .14), .02, name=bone)
    k.cushion(C, "seat", (0, -.60, .825), (.24, .50, .12), .04, 5)


# ---------- UV: a lateral pintada cai no retangulo das chamas; o resto da pintura, num canto liso ----------
def uv_of(ob, lay):
    me = ob.data
    n = len(me.loops)
    co = np.empty(len(me.vertices) * 3, np.float32)
    me.vertices.foreach_get("co", co)
    co = co.reshape(-1, 3)
    vi = np.empty(n, np.int32)
    me.loops.foreach_get("vertex_index", vi)
    P = co[vi]
    nor, mi, tot = np.empty(len(me.polygons) * 3, np.float32), np.empty(len(me.polygons), np.int32), np.empty(len(me.polygons), np.int32)
    me.polygons.foreach_get("normal", nor)
    me.polygons.foreach_get("material_index", mi)
    me.polygons.foreach_get("loop_total", tot)
    N, M = np.repeat(nor.reshape(-1, 3), tot, 0), np.repeat(mi, tot)
    paint = np.array([m is not None and m.name.split(".")[0] == "paint" for m in me.materials] or [False])[M]
    ax = np.abs(N).argmax(1)
    uv = np.where((ax == 0)[:, None], P[:, [1, 2]], np.where((ax == 1)[:, None], P[:, [0, 2]], P[:, [0, 1]]))
    lado = np.abs(P[:, 0]) > .5
    side = np.stack([(2.86 - P[:, 1] - BOX[0]) / (BOX[1] - BOX[0]), (P[:, 2] - BOX[2]) / (BOX[3] - BOX[2])], 1)
    canto = (P[:, 1] > 2.60) & (np.abs(N[:, 0]) < .70) & (N[:, 1] > .4) & (np.abs(P[:, 0]) > .595)
    side[canto, 0] = ((2.86 - 2.64) - (.935 - np.abs(P[canto, 0])) * 1.15 - BOX[0]) / (BOX[1] - BOX[0])     # o canto facetado continua a lateral
    vira = (np.abs(N[:, 0]) > .70) | (canto & (np.abs(N[:, 0]) > .30))      # faces da lateral; capo, frente e tampa ficam lisos
    uv = np.where(paint[:, None], np.where((vira & lado)[:, None], side, np.array((.01, .985))), uv)
    lay.data.foreach_set("uv", uv.astype(np.float32).ravel())


# ---------- colisao: poucos solidos convexos por osso ----------
def collision():
    k = bv.Kit(4)
    k.mat("col_metal", (.2, .5, .9), gta_collision="CAR_METAL")
    k.mat("col_glass", (.4, .9, .9), alpha=.4, gta_collision="CAR_GLASS_WEAK")
    k.mat("col_rubber", (.2, .2, .2), gta_collision="RUBBER")
    bones(k)
    def hull(bone, mat, pts, name):
        bm = bmesh.new()
        for p in pts:
            bm.verts.new(p)
        r = bmesh.ops.convex_hull(bm, input=bm.verts)
        bmesh.ops.delete(bm, geom=[g for g in r["geom_interior"] if isinstance(g, bmesh.types.BMVert)], context="VERTS")
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        k.add(bm, bone, mat, name=name, flat=True)
    def slab(y0, y1, lo, hi, g=.0):
        return [(s * (side_x(y, z(y)) - g), y, z(y)) for y in (y0, y1) for z in (lo, hi) for s in (-1, 1)]
    c = crease
    hull("chassis", "col_metal", slab(AXF - .70, AXR + .70, lambda y: .345, lambda y: .56, .02), "chassis.floor")
    hull("chassis", "col_metal", slab(2.62, 1.20, lambda y: 1.0, lambda y: top(y) - .02, .01) + slab(2.62, 1.20, lambda y: .96, c, .01), "chassis.front")
    hull("chassis", "col_metal", [(s * .40, y, z) for s in (-1, 1) for y in (2.62, 1.20) for z in (.42, .97)], "chassis.frunk")
    hull("chassis", "col_metal", slab(-1.0, -2.80, lambda y: 1.0, c, .01) + slab(-1.0, -2.80, c, lambda y: top(y) - .01, .01), "chassis.bed")
    hull("chassis", "col_metal", [(s * .40, y, z) for s in (-1, 1) for y in (-1.0, -2.75) for z in (.45, 1.0)], "chassis.rear")
    hull("chassis", "col_metal", [(s * (edge(y) - .01), y, top(y) - h) for s in (-1, 1) for y in (APEX, -1.0) for h in (.005, .07)], "chassis.roof")
    hull("bumper_f", "col_metal", [(x, nose_y(x, z) - d, z) for x in (-.90, -.60, .60, .90) for z in (.38, 1.0) for d in (0, .12)], "bumper_f.0")
    hull("bumper_r", "col_metal", [(x, y, z) for x in (-.90, .90) for z in (.45, .72) for y in (-2.82, -2.66)], "bumper_r.0")
    hull("bonnet", "col_metal", [(s * (edge(y) - .01), y, top(y) - h) for s in (-1, 1) for y in (2.62, 1.50) for h in (.0, .03)], "bonnet.0")
    hull("boot", "col_metal", [(s * (tail_x(z) - .01), tail_y(z) + d, z) for s in (-1, 1) for z in (.73, 1.21, 1.33) for d in (0, .05)], "boot.0")
    hull("windscreen", "col_glass", [(s * (edge(y) - .01), y, top(y) - h) for s in (-1, 1) for y in (1.48, .34) for h in (.0, .02)], "windscreen.0")
    hull("windscreen_r", "col_glass", [(s * (edge(y) - .01), y, top(y) - h) for s in (-1, 1) for y in (.26, -1.0) for h in (.0, .02)], "windscreen_r.0")
    for s, d, w in ((-1, "dside", "l"), (1, "pside", "r")):
        for e, y0, y1 in (("f", DF - .01, DM + .01), ("r", DM - .01, DR + .01)):
            hull("door_%s_%s" % (d, e), "col_metal", [(s * (side_x(y, z) - g), y, z) for y in (y0, y1) for z in (SILL, c(y)) for g in (0, .08)], "door_%s_%s.0" % (d, e))
        for e, P in (("f", [(1.30, c(1.30) + .02), (1.25, rail(1.25)), (APEX, rail(APEX)), (DM + .02, rail(DM)), (DM + .02, c(DM) + .02)]), ("r", [(DM - .02, c(DM) + .02), (DM - .02, rail(DM)), (-.70, rail(-.70)), (DR + .02, c(DR) + .02)])):
            hull("window_%s%s" % (w, e), "col_glass", [(s * (side_x(y, z) - g), y, z) for y, z in P for g in (0, .02)], "window_%s%s.0" % (w, e))
        for y, e in ((AXF, "f"), (AXR, "r")):
            hull("wheel_" + w + e, "col_rubber", [bv.place(x, TIRE_R, 2 * math.pi * i / 20, (s * TRACK, y, TIRE_R), s) for i in range(20) for x in (-TIRE_W / 2, TIRE_W / 2)], "wheel_%s%s.0" % (w, e))
    return k.finish("chassis", lambda o, l: None)


# ---------- pintura ----------
def flames():
    """(s, z) em metros: s = distancia da frente ao longo da lateral; cada lingua e (s, z, raio, comprimento, subida, onda)"""
    T = fl.tongue
    shapes = [([(-.10, .93, .035), (.05, .95, .075), (.35, 1.01, .085), (.85, 1.08, .075), (1.35, 1.07, .095), (1.74, .93, .115), (1.84, .77, .115), (1.80, .60, .085)], (1.0, .94)),
              ([(-.11, .81, .020), (.02, .84, .035), (.14, .92, .05)], (.95, 1.0)),
              # em cima do arco e no triangulo do para-lama
              T(.15, 1.03, .045, .95, .20, .018, .9), T(.70, 1.12, .042, 1.00, .22, -.022, .95), T(1.15, 1.12, .045, 1.25, .16, .040, .95, turns=1.1),
              # leva principal, pelas portas
              T(1.45, 1.05, .055, 2.05, .13, -.055, 1, turns=1.2), T(1.62, .99, .045, 1.35, .03, .050, .95), T(1.70, .92, .060, 3.05, .24, -.075, 1, turns=1.35), T(1.80, .84, .042, 1.45, .05, .045, .95, turns=1.1),
              T(1.80, .77, .056, 2.55, .16, -.065, 1, turns=1.3), T(1.82, .69, .040, 1.30, .01, .040, .95), T(1.80, .62, .050, 2.10, .16, -.050, 1, turns=1.2), T(1.78, .555, .034, 1.35, .05, .024, .9),
              # atras da roda traseira
              T(4.36, 1.12, .040, 1.22, .06, .030, .9), T(4.88, 1.00, .058, .70, .13, -.022, .95), T(5.00, .885, .052, .60, .06, .022, .95), T(5.04, .775, .040, .50, .05, -.016, .9)]
    holes = [T(.50, 1.055, .017, .55, .035, .008, drop=True), T(1.30, 1.06, .015, .40, .0, -.010, drop=True), T(2.10, .885, .017, .62, .04, -.018, drop=True), T(1.93, .665, .014, .42, .01, .014, drop=True)]
    ghosts = [T(1.2, 1.12, .07, 3.3, .24, .06, 1), T(1.6, .92, .09, 3.7, .22, -.09, 1, turns=1.4), T(1.7, .66, .08, 3.1, .20, .08, 1, turns=1.2), T(4.5, .92, .07, 1.2, .10, .04, .8)]
    return shapes, holes, ghosts


def save_png(path, rgb, alpha=None):
    H, W = rgb.shape[:2]
    a = np.ones((H, W, 4), np.float32)
    a[..., :3] = fl.srgb(rgb)
    if alpha is not None:
        a[..., 3] = alpha
    im = bpy.data.images.new(os.path.basename(path), W, H, alpha=alpha is not None)
    im.alpha_mode = "CHANNEL_PACKED" if alpha is not None else "STRAIGHT"
    im.pixels.foreach_set(a.ravel())
    im.filepath_raw, im.file_format = path, "PNG"
    im.save()
    return im


def paint_maps(out, name, width):
    rgb, al = fl.paint(*flames(), BOX, (width, width // 4))
    base = np.array((.0035, .0035, .0042), np.float32)
    full = save_png(os.path.join(out, name + "_paint.png"), rgb + base * (1 - al[..., None]))
    clean = np.where(al[..., None] > .002, rgb / np.maximum(al, .002)[..., None], 0)
    save_png(os.path.join(out, name + "_sign_1.png"), np.clip(clean, 0, 1), al)      # adesivo do jogo: cor com transparencia
    return full


def use_paint(img):
    for m in bpy.data.materials:
        if m.name.split(".")[0] == "paint" and m.node_tree and not any(n.type == "TEX_IMAGE" for n in m.node_tree.nodes):
            t = m.node_tree.nodes.new("ShaderNodeTexImage")
            t.image, t.extension = img, "EXTEND"
            m.node_tree.links.new(t.outputs["Color"], m.node_tree.nodes["Principled BSDF"].inputs["Base Color"])


def wipe():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    for c in (bpy.data.meshes, bpy.data.materials, bpy.data.lights, bpy.data.cameras):
        for x in list(c):
            c.remove(x)


def export(path):
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_apply=False, export_yup=True, export_extras=True, export_animations=False, export_image_format="AUTO")


def main():
    op = json.loads(sys.argv[sys.argv.index("--") + 1])
    out, name = op["out"], op.get("name", "wedge")
    os.makedirs(out, exist_ok=True)
    t = time.time()
    pic = os.path.join(out, name + "_paint.png")
    if op.get("keep_paint") and os.path.exists(pic):
        img = bpy.data.images.load(pic)
    else:
        img = paint_maps(out, name, op.get("paint", 4096))
    img.name = name + "_paint"
    print("TRUCK paint %.0f s" % (time.time() - t))
    for n in op.get("levels", [0, 1, 2, 3, 4]):
        wipe()
        k, nodes, obs = build(n, name)
        use_paint(img)
        nodes["chassis"]["katana"] = {"kind": "vehicle", "level": n, "mass": 3100}
        lo = [min((o.matrix_world @ Vector(c))[i] for o in obs for c in o.bound_box) for i in range(3)] if not bpy.context.view_layer.update() else 0
        hi = [max((o.matrix_world @ Vector(c))[i] for o in obs for c in o.bound_box) for i in range(3)]
        print("TRUCK level %d: %d triangles, %d bones, size %.3f x %.3f x %.3f m (%.0f s)" % (n, bv.tris(obs), len(nodes), hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2], time.time() - t))
        if n == 0 or n == op.get("shot_level"):
            if op.get("shots"):
                import bl_studio
                bl_studio.shoot(op, out, name)
        export(os.path.join(out, name + ("" if n == 0 else "_lod%d" % n) + ".glb"))
    if op.get("collision", True):
        wipe()
        nodes, obs = collision()
        print("TRUCK collision: %d solids, %d triangles" % (len(obs), bv.tris(obs)))
        export(os.path.join(out, name + "_col.glb"))


main()
