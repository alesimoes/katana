extends SkeletonModifier3D
# Pano e cabelo que balancam: as correntes de ossos cape_c_e, skirt_c_e e hair_c_e (coluna, elo) viram pontos com peso, ar, vento e inercia, que nao
# entram no corpo. As mesmas contas estao em js/sway.js (navegador) e Rules/KSway.h (Unreal); tools/movetest/sway.mjs, .gd e .cpp as comparam.
# Os numeros vem de data/rules.json ("sway"). Longe da camera nada disto corre: fica o balanco gravado na animacao.
# Vale para qualquer modelo com esses ossos: load("res://scripts/sway.gd").attach(modelo, corpo). Com life.sway (a superficie da roupa, de
# data/motion/<pessoa>.json) no terceiro valor, a tranca bate na roupa de verdade, e nao em capsulas.

const KINDS := ["cape", "skirt", "hair"]
# capsulas do corpo: de osso a osso, com o raio que se quer. Cada ponto do pano para nele, ou onde ja estava na pose de descanso, se era mais perto
const BODY := {
	"cape": [["pelvis", "chest", 0.15], ["chest", "neck_1", 0.13], ["thigh_L", "shin_L", 0.11], ["thigh_R", "shin_R", 0.11], ["shin_L", "foot_L", 0.08], ["shin_R", "foot_R", 0.08], ["upper_arm_L", "forearm_L", 0.06], ["upper_arm_R", "forearm_R", 0.06]],
	"skirt": [["thigh_L", "shin_L", 0.125], ["thigh_R", "shin_R", 0.125], ["shin_L", "foot_L", 0.085], ["shin_R", "foot_R", 0.085], ["foot_L", "toes_L", 0.07], ["foot_R", "toes_R", 0.07]],
	"hair": [["neck_1", "head", 0.08], ["head", "head", 0.12], ["spine_2", "chest", 0.17], ["chest", "neck_1", 0.14], ["upper_arm_L", "forearm_L", 0.055], ["upper_arm_R", "forearm_R", 0.055]],
}

class Net:
	var ring := false
	var nc := 0
	var nl := 0
	var w := 0
	var u := 0
	var bones := PackedInt32Array()          # coluna * elos + elo
	var turn: Array[Quaternion] = []
	var home := PackedVector3Array()
	var long := PackedFloat32Array()
	var wide := PackedFloat32Array()
	var shape := 0.0
	var top := 0.0
	var give := 0.0
	var calm := 0.0
	var p := PackedVector3Array()
	var v := PackedVector3Array()
	var g0 := PackedVector3Array()
	var mid := Vector3.ZERO
	var away := PackedVector3Array()
	var from := PackedInt32Array()
	var to := PackedInt32Array()
	var thick := PackedFloat32Array()        # o menor de cada capsula, para a saia; abaixo, por capsula * pontos + ponto:
	var most := PackedFloat32Array()
	var all := PackedFloat32Array()          # o ponto
	var above := PackedFloat32Array()        # o meio do elo acima dele
	var side := PackedFloat32Array()         # o meio ate a coluna do lado
	var a0 := PackedVector3Array()
	var b0 := PackedVector3Array()
	var coat: Coat = null


# a roupa de verdade: amostras da superficie, que andam com a pele, e o que a tranca guarda de um quadro para o outro
class Coat:
	var bones := PackedInt32Array()
	var back: Array[Transform3D] = []        # o inverso do descanso de cada um
	var at := PackedVector3Array()           # na pose de descanso, no espaco do modelo
	var out := PackedVector3Array()
	var who := PackedInt32Array()            # por amostra, 3 ossos (em bones) e 3 pesos
	var part := PackedFloat32Array()
	var p := PackedVector3Array()
	var n := PackedVector3Array()
	var p0 := PackedVector3Array()
	var chest := 0
	var rad := PackedFloat32Array()
	var mix := PackedFloat32Array()
	var skip2 := PackedFloat32Array()        # o menor que dois elos seguidos ficam de ponta a ponta
	var up := PackedVector3Array()
	var head := PackedVector3Array()
	var body := PackedVector3Array()
	var twist := Quaternion.IDENTITY
	var stops: Array[PackedInt32Array] = []  # capsulas: pescoco, cabeca e a aljava, de osso a osso
	var ends: Array[PackedVector3Array] = []
	var all: Array[PackedFloat32Array] = []
	var half: Array[PackedFloat32Array] = []
	var a := PackedVector3Array()
	var b := PackedVector3Array()
	var goal := PackedVector3Array()         # raiz de cada coluna e para onde cada elo aponta, pela cabeca e pelo peito
	var chin := PackedVector3Array()
	var front := PackedVector3Array()
	var ua := Vector3.ZERO

static var R: Dictionary = JSON.parse_string(FileAccess.get_file_as_string("res://data/rules.json")).get("sway", {}) if FileAccess.file_exists("res://data/rules.json") else {}
static var blow := 0.8          # forca do vento de agora, em metros por segundo: quem muda o tempo muda isto
static var running := 0         # quantas pessoas balancam neste quadro
static var frame := -1

var nets: Array[Net] = []
var body: Node3D                # onde os pes estao: a altura dele e a do chao
var last := Vector3.INF
var clock := 0.0


static func attach(model: Node3D, who: Node3D, cloth := {}) -> void:
	if R.is_empty() or not R.get("on", true):
		return
	for s: Skeleton3D in model.find_children("*", "Skeleton3D", true, false):
		var m: SkeletonModifier3D = load("res://scripts/sway.gd").new()
		m.name = "Sway"
		if m.setup(s, who, cloth):
			s.add_child(m)      # o ultimo filho: corre depois de pes, cabeca e mira
		else:
			m.free()


func setup(s: Skeleton3D, who: Node3D, cloth := {}) -> bool:
	body = who
	for kind in KINDS:
		var n := Net.new()
		n.ring = kind == "skirt"
		while s.find_bone("%s_%d_0" % [kind, n.nc]) >= 0:
			var e := 0
			while s.find_bone("%s_%d_%d" % [kind, n.nc, e]) >= 0:
				n.bones.append(s.find_bone("%s_%d_%d" % [kind, n.nc, e]))
				e += 1
			n.nl = e
			n.nc += 1
		if n.nc < 2 or n.bones.size() != n.nc * n.nl:
			continue
		n.u = s.get_bone_parent(n.bones[0])
		if n.u < 0:
			continue
		n.w = n.nl + 1
		n.shape = R[kind].shape
		n.top = R[kind].top
		n.give = R[kind].wide
		n.calm = R[kind].calm
		var rest := PackedVector3Array()
		var up := s.get_bone_global_rest(n.u)
		var uq := up.basis.get_rotation_quaternion()
		for c in n.nc:
			for e in n.nl:
				var g := s.get_bone_global_rest(n.bones[c * n.nl + e])
				rest.append(g.origin)
				n.turn.append(uq.inverse() * g.basis.get_rotation_quaternion())
			var z := s.get_bone_global_rest(n.bones[c * n.nl + n.nl - 1])
			rest.append(z.origin + z.basis.get_rotation_quaternion() * Vector3.UP * (rest[-1].distance_to(rest[-2]) if n.nl > 1 else 0.2))
		var count := rest.size()
		for i in count:
			n.home.append(uq.inverse() * (rest[i] - up.origin))
			n.long.append(rest[i].distance_to(rest[i + 1]) if i % n.w < n.nl else 0.0)
			n.wide.append(rest[i].distance_to(rest[(i + n.w) % count]))
		n.v.resize(count)
		if n.ring:
			var m := Vector3.ZERO
			for c in n.nc:
				m += rest[c * n.w] / n.nc
			n.mid = uq.inverse() * (m - up.origin)
			for c in n.nc:
				var d := rest[c * n.w + n.nl] - m
				n.away.append(uq.inverse() * Vector3(d.x, 0, d.z).normalized())
		for b in BODY[kind]:
			var i := s.find_bone(b[0])
			var j := s.find_bone(b[1])
			if i < 0 or j < 0:
				continue
			var r: float = b[2]
			var a := s.get_bone_global_rest(i).origin
			var z := s.get_bone_global_rest(j).origin
			var low := r
			for q in count:
				var fit := func(p: Vector3) -> float: return minf(r, 0.97 * p.distance_to(_near(p, a, z)))
				n.all.append(fit.call(rest[q]))
				n.above.append(fit.call((rest[q] + rest[q - 1]) * 0.5) if q % n.w else 0.0)
				n.side.append(fit.call((rest[q] + rest[(q + n.w) % count]) * 0.5))
				if q % n.w:
					low = minf(low, n.all[-1])
			n.from.append(i)
			n.to.append(j)
			n.thick.append(low)
			n.most.append(r)
		if kind == "hair" and not cloth.is_empty() and R.has("braid"):
			n.coat = _dress(s, n, cloth, rest)
		nets.append(n)
	return not nets.is_empty()


func _dress(s: Skeleton3D, n: Net, k: Dictionary, rest: PackedVector3Array) -> Coat:
	var c := Coat.new()
	var count := rest.size()
	c.chest = s.find_bone(k.chest)
	if c.chest < 0 or k.rad.size() != count:
		return null
	for b in k.bones:
		var i := s.find_bone(b)
		if i < 0:
			return null
		c.bones.append(i)
		c.back.append(s.get_bone_global_rest(i).affine_inverse())
	for i in range(0, k.at.size(), 12):
		c.at.append(Vector3(k.at[i], k.at[i + 1], k.at[i + 2]) * 1e-4)
		c.out.append(Vector3(k.at[i + 3], k.at[i + 4], k.at[i + 5]) * 1e-3)
		var sum := float(k.at[i + 7] + k.at[i + 9] + k.at[i + 11])      # os pesos vem arredondados: a soma tem de dar 1, senao o ponto foge da origem
		for e in 3:
			c.who.append(int(k.at[i + 6 + 2 * e]))
			c.part.append(float(k.at[i + 7 + 2 * e]) / sum)
	c.p.resize(c.at.size())
	c.n.resize(c.at.size())
	var uq := s.get_bone_global_rest(n.u).basis.get_rotation_quaternion().inverse()
	var cq := s.get_bone_global_rest(c.chest).basis.get_rotation_quaternion().inverse()
	c.twist = (uq * cq.inverse()).inverse()
	for i in count:
		var e := i % n.w
		var z := clampf((e + 0.5) / (0.67 * n.nl), 0.0, 1.0)
		z *= z * (3.0 - 2.0 * z)
		var d := rest[i + 1] - rest[i] if e < n.nl else Vector3.ZERO
		c.rad.append(k.rad[i])
		c.up.append(cq * Vector3(k.up[3 * i], k.up[3 * i + 1], k.up[3 * i + 2]))
		c.mix.append(z * float(k.on[i + 1]) if e < n.nl else 0.0)
		c.head.append(uq * d)
		c.body.append(cq * d)
		c.skip2.append(minf(0.93 * (n.long[i] + n.long[i + 1]), 0.97 * rest[i].distance_to(rest[i + 2])) if e + 2 <= n.nl else 0.0)
	var nk := s.find_bone("neck_1")
	var hd := s.find_bone("head")
	if nk >= 0 and hd >= 0:      # pescoco e cabeca: cada no, e o meio de cada elo, para na capsula, ou onde ja estava no descanso
		var h := s.get_bone_global_rest(hd).origin
		var low := s.get_bone_global_rest(nk).origin
		var size_ := h.distance_to(low) / 0.14
		var tip := h + Vector3(0, 0.1, 0.02) * size_
		_stop(s, c, nk, hd, low, h, 0.1 * size_, rest, n.w)
		_stop(s, c, hd, hd, h, tip, 0.115 * size_, rest, n.w)
	if k.get("load", []).size() == 7 and s.find_bone(k.load_bone) >= 0:
		var b := s.find_bone(k.load_bone)
		_stop(s, c, b, b, Vector3(k.load[0], k.load[1], k.load[2]), Vector3(k.load[3], k.load[4], k.load[5]), k.load[6], PackedVector3Array(), n.w)
	return c


func _stop(s: Skeleton3D, c: Coat, i: int, j: int, a: Vector3, b: Vector3, r: float, rest: PackedVector3Array, w: int) -> void:
	var all := PackedFloat32Array()
	var half := PackedFloat32Array()
	for q in rest.size():
		all.append(minf(r, 0.97 * rest[q].distance_to(_near(rest[q], a, b))))
		var m := (rest[q] + rest[q - 1]) * 0.5 if q % w else rest[q]
		half.append(minf(r, 0.97 * m.distance_to(_near(m, a, b))))
	if rest.is_empty():      # a aljava: a mesma grossura para todos, e so nos nos
		all.append(r)
	c.stops.append(PackedInt32Array([i, j]))
	c.ends.append(PackedVector3Array([s.get_bone_global_rest(i).affine_inverse() * a, s.get_bone_global_rest(j).affine_inverse() * b]))
	c.all.append(all)
	c.half.append(half)


static func _near(p: Vector3, a: Vector3, b: Vector3) -> Vector3:
	var d := b - a
	return a + d * clampf((p - a).dot(d) / maxf(d.length_squared(), 1e-9), 0.0, 1.0)


static func wind(time: float, force: float) -> Vector3:      # rajadas que vao e voltam
	var g := force * (0.55 + 0.3 * sin(time * 0.9) + 0.25 * sin(time * 2.3 + 1.1) + 0.12 * sin(time * 5.7))
	var a := 0.7 + 0.35 * sin(time * 0.21)
	return Vector3(g * sin(a), 0, g * cos(a))


func _process_modification() -> void:
	var s := get_skeleton()
	var delta := get_physics_process_delta_time() if s and s.modifier_callback_mode_process == Skeleton3D.MODIFIER_CALLBACK_MODE_PROCESS_PHYSICS else get_process_delta_time()
	if s == null or delta <= 0.0:
		return
	var cam := get_viewport().get_camera_3d() if is_inside_tree() else null
	var tick := Engine.get_process_frames()
	if tick != frame:
		frame = tick
		running = 0
	if not s.is_visible_in_tree() or running >= int(R.people) or (cam and cam.global_position.distance_to(s.global_position) > float(R.far)):
		last = Vector3.INF      # volta a balancar de onde a animacao estiver
		return
	running += 1
	clock += delta
	var feet := body.global_position.y if body else s.global_position.y
	if body is CharacterBody3D and not (body as CharacterBody3D).is_on_floor():
		feet -= 100.0      # no ar nao ha chao debaixo dos pes para a barra bater
	step(s, delta, s.global_transform, wind(clock, blow), feet)


# at: onde o esqueleto esta no mundo; air: o vento, metros por segundo; floor_y: altura do chao
func step(s: Skeleton3D, delta: float, at: Transform3D, air_way: Vector3, floor_y: float) -> void:
	var steps := clampi(ceili(delta * float(R.rate) - 1e-6), 1, int(R.steps))
	var h := minf(delta, 0.05) / steps
	var size_ := at.basis.get_scale().x
	var tq := at.basis.get_rotation_quaternion()
	var fresh := last == Vector3.INF
	var moved := Vector3.ZERO if fresh else at.origin - last
	var skip := moved.length() > float(R.jump)      # trocou de lugar: o pano vai junto
	last = at.origin
	var drag: float = R.air
	var gravity: float = R.gravity
	var fold: float = R.fold
	var turns := int(R.turns)
	var k := 1.0 / (1.0 + h * drag)
	var push_ := air_way * drag - Vector3(0, gravity, 0)
	for n in nets:
		if n.coat:
			_braid(s, n, delta, at, air_way, floor_y, fresh, skip, moved)
			continue
		var count := n.nc * n.w
		var u := s.get_bone_global_pose(n.u)
		var ua := at * u.origin
		var uq := tq * u.basis.get_rotation_quaternion()
		var g1 := PackedVector3Array()
		g1.resize(count)
		for i in count:
			g1[i] = ua + uq * n.home[i] * size_
		var a1 := PackedVector3Array()
		var b1 := PackedVector3Array()
		for c in n.from.size():
			a1.append(at * s.get_bone_global_pose(n.from[c]).origin)
			b1.append(at * s.get_bone_global_pose(n.to[c]).origin)
		if fresh:      # comeca de onde a animacao o deixou
			n.p.resize(count)
			n.v.fill(Vector3.ZERO)
			for c in n.nc:
				for e in n.nl:
					var g := s.get_bone_global_pose(n.bones[c * n.nl + e])
					n.p[c * n.w + e] = at * g.origin
					if e == n.nl - 1:
						n.p[c * n.w + e + 1] = at * g.origin + tq * g.basis.get_rotation_quaternion() * Vector3.UP * n.long[c * n.w + e] * size_
		if fresh or skip:
			if skip:
				for i in count:
					n.p[i] += moved
			n.g0 = g1
			n.a0 = a1
			n.b0 = b1
		var mid := ua + uq * n.mid * size_
		var away := PackedVector3Array()
		for d in n.away:
			var w := uq * d
			away.append(Vector3(w.x, 0, w.z).normalized())
		var was := PackedVector3Array()
		was.resize(count)
		var a := PackedVector3Array()
		a.resize(a1.size())
		var b := PackedVector3Array()
		b.resize(a1.size())
		for z in range(1, steps + 1):
			var t := float(z) / steps
			for i in a.size():
				a[i] = n.a0[i].lerp(a1[i], t)
				b[i] = n.b0[i].lerp(b1[i], t)
			for i in count:
				var goal := n.g0[i].lerp(g1[i], t)
				if i % n.w == 0:
					n.p[i] = goal
					was[i] = goal
					continue
				var q := n.p[i]
				var whole := (g1[i] - n.g0[i]) / (h * steps)
				n.v[i] = whole + ((n.v[i] + (push_ + (goal - q) * n.shape) * h) * k - whole).limit_length(n.top)      # a batida da perna nao vira estilingue
				was[i] = q
				n.p[i] = q + n.v[i] * h
			for it in turns:
				_width(n, size_)
				for i in count:
					if i % n.w > 1:      # nem dobra ao meio: presa pela roda da barra, a saia ficaria de pe
						var d := n.p[i] - n.p[i - 2]
						var l := maxf(d.length(), 1e-6)
						var lo := fold * (n.long[i - 2] + n.long[i - 1]) * size_
						if l < lo:
							n.p[i] += d * ((lo - l) / l)
				if n.ring:
					_legs(n, a, b, mid, away, size_)
				else:
					_push(n, a, b, size_)
				for i in count:
					if i % n.w:
						var o := n.p[i - 1]
						var d := n.p[i] - o
						n.p[i] = o + d * (n.long[i - 1] * size_ / maxf(d.length(), 1e-6))
						if n.p[i].y < floor_y + 0.012:
							n.p[i].y = floor_y + 0.012
			for i in count:
				if i % n.w:
					n.v[i] = (n.p[i] - was[i]) / h
			var soft := minf(0.5, n.calm * h)
			for c in n.nc - (0 if n.ring else 1):      # o pano se freia por dentro: vizinhos andam juntos
				for e in range(1, n.nl + 1):
					var i := c * n.w + e
					var j := (i + n.w) % count
					var d := (n.v[j] - n.v[i]) * soft
					n.v[i] += d
					n.v[j] -= d
		n.g0 = g1
		n.a0 = a1
		n.b0 = b1
		_write(s, n, at, u)


# a tranca com a roupa: cada coluna e uma corda grossa, sem ligacao com a outra. As mesmas regras do balanco gravado (motion/swing.c), com menos passos
func _braid(s: Skeleton3D, n: Net, delta: float, at: Transform3D, air_way: Vector3, floor_y: float, fresh: bool, skip: bool, moved: Vector3) -> void:
	var c := n.coat
	var K: Dictionary = R.braid
	var w := n.w
	var nl := n.nl
	var count := n.nc * w
	var steps := clampi(ceili(delta * float(R.rate) - 1e-6), 1, int(R.steps))
	var h := minf(delta, 0.05) / steps
	var size_ := at.basis.get_scale().x
	var tq := at.basis.get_rotation_quaternion()
	var gravity: float = R.gravity
	var turns := int(K.turns)
	var shape: float = K.shape
	var tail: float = K.tail
	var most: float = K.top
	var calm: float = K.calm
	var drag: float = R.air
	var slide := maxf(0.0, 1.0 - float(K.slide) * h)
	# onde tudo esta agora: cabeca, peito, capsulas e a roupa
	var u := s.get_bone_global_pose(n.u)
	var uq := tq * u.basis.get_rotation_quaternion()
	var chest := s.get_bone_global_pose(c.chest).basis.get_rotation_quaternion()
	var cq := tq * chest
	var ua := at * u.origin
	var root1 := PackedVector3Array()
	var chin1 := PackedVector3Array()
	var front1 := PackedVector3Array()
	var side := PackedVector3Array()
	for i in count:
		root1.append(ua + uq * n.home[i] * size_ if i % w == 0 else Vector3.ZERO)
		chin1.append(uq * c.head[i])
		front1.append(cq * c.body[i])
		side.append(cq * c.up[i])
	var a1 := PackedVector3Array()
	var b1 := PackedVector3Array()
	for z in c.stops.size():
		a1.append(at * (s.get_bone_global_pose(c.stops[z][0]) * c.ends[z][0]))
		b1.append(at * (s.get_bone_global_pose(c.stops[z][1]) * c.ends[z][1]))
	var skin: Array[Transform3D] = []
	for b in c.bones.size():
		skin.append(at * s.get_bone_global_pose(c.bones[b]) * c.back[b])
	var cloth := c.p
	var cn := c.n
	var who := c.who
	var part := c.part
	for i in c.at.size():
		var q := c.at[i]
		var d := c.out[i]
		var t0 := skin[who[3 * i]]
		var x := part[3 * i]
		if x > 0.999:
			cloth[i] = t0 * q
			cn[i] = (t0.basis * d).normalized()
			continue
		var sum := (t0 * q) * x
		var dir := (t0.basis * d) * x
		for e in range(3 * i + 1, 3 * i + 3):
			x = part[e]
			if x > 0.0:
				var t1 := skin[who[e]]
				sum += (t1 * q) * x
				dir += (t1.basis * d) * x
		cloth[i] = sum
		cn[i] = dir.normalized()
	if fresh:      # comeca de onde a animacao o deixou
		n.p.resize(count)
		n.v.fill(Vector3.ZERO)
		for q in n.nc:
			for e in nl:
				var g := s.get_bone_global_pose(n.bones[q * nl + e])
				n.p[q * w + e] = at * g.origin
				if e == nl - 1:
					n.p[q * w + e + 1] = at * g.origin + tq * g.basis.get_rotation_quaternion() * Vector3.UP * n.long[q * w + e] * size_
	elif skip:
		for i in count:
			n.p[i] += moved
	if fresh or skip or c.p0.is_empty():
		c.a = a1
		c.b = b1
		c.goal = root1
		c.chin = chin1
		c.front = front1
		c.ua = ua
		c.p0 = cloth.duplicate()
	var p := n.p
	var v := n.v
	var ride := ua - c.ua
	var whole := ride / (h * steps)
	# quanto a cabeca esta virada em relacao ao peito, desde o descanso: a raiz da tranca dobra mais
	var tw := u.basis.get_rotation_quaternion().inverse() * chest * c.twist
	var yaw := rad_to_deg(2.0 * acos(clampf(absf(tw.w), 0.0, 1.0)))
	var co := PackedFloat32Array()
	var si := PackedFloat32Array()
	for e in nl:
		var x := deg_to_rad(minf(40.0 + 1.3 * yaw if e == 0 else 50.0 + 1.2 * yaw if e == 1 else 70.0, 105.0))
		co.append(cos(x))
		si.append(sin(x))
	# a roupa perto de cada elo, uma vez por quadro
	var close: Array[PackedInt32Array] = []
	for i in count:
		var l := PackedInt32Array()
		if i % w < nl:
			var m := (p[i] + p[i + 1]) * 0.5 + ride
			var r := (0.1 + n.long[i] * 0.5) * size_
			r *= r
			for k in cloth.size():
				if m.distance_squared_to(cloth[k]) < r:
					l.append(k)
		close.append(l)
	var goal := PackedVector3Array()
	goal.resize(count)
	var was := PackedVector3Array()
	was.resize(count)
	var hit := PackedVector3Array()
	hit.resize(count)
	var a := PackedVector3Array()
	a.resize(a1.size())
	var b := PackedVector3Array()
	b.resize(a1.size())
	for z in range(1, steps + 1):
		var t := float(z) / steps
		for i in a.size():
			a[i] = c.a[i].lerp(a1[i], t)
			b[i] = c.b[i].lerp(b1[i], t)
		for i in count:
			var e := i % w
			if e == 0:
				var g := c.goal[i].lerp(root1[i], t)
				goal[i] = g
				was[i] = g
				p[i] = g
				continue
			var k := i - 1
			goal[i] = goal[k] + c.chin[k].lerp(chin1[k], t).lerp(c.front[k].lerp(front1[k], t), c.mix[k]).normalized() * n.long[k] * size_
			was[i] = p[i]
			var x := v[i] + ((whole - v[i]) * calm + (air_way - v[i]) * drag) * h
			x.y -= gravity * h
			p[i] = (p[i] + x * h).lerp(goal[i], (shape - (shape - tail) * (e - 1) / nl) * h * h)
		# o plano da roupa em cada ponto testado, uma vez por passo
		var on := PackedInt32Array()
		var part_ := PackedFloat32Array()
		var deep := PackedFloat32Array()
		var out := PackedVector3Array()
		for i in count:
			if i % w == nl:
				continue
			for x: float in [0.5, 1.0]:
				var q := p[i].lerp(p[i + 1], x)
				var g := _face(c, cloth, cn, close[i], t, q, side[i].lerp(side[i + 1], x), size_)
				if g.w < 8.0:
					var d := Vector3(g.x, g.y, g.z)
					on.append(i)
					part_.append(x)
					out.append(d)
					deep.append(lerpf(c.rad[i], c.rad[i + 1], x) * size_ - g.w + d.dot(q))      # o plano: dentro quando d.dot(ponto) e menor
		hit.fill(Vector3.ZERO)
		for it in turns:
			for i in count:
				if i % w == nl:
					continue
				var d := p[i + 1] - p[i]
				var l := maxf(d.length(), 1e-6)
				d *= (l - n.long[i] * size_) / l
				if i % w:
					p[i] += d * 0.35
					p[i + 1] -= d * 0.65
				else:
					p[i + 1] -= d
			for i in count:
				if i % w == 0:
					continue
				if a.size() > 2:
					var k := a.size() - 1
					var d := p[i] - _near(p[i], a[k], b[k])
					var l := d.length()
					var r := c.all[k][0] * size_
					if l < r and l > 1e-6:
						p[i] += d * ((r - l) / l)
				if p[i].y < floor_y + 0.012:
					p[i].y = floor_y + 0.012
			for i in count:      # e grossa: nao dobra ao meio
				if i % w + 2 > nl:
					continue
				var d := p[i + 2] - p[i]
				var l := maxf(d.length(), 1e-6)
				var lo := c.skip2[i] * size_
				if l < lo:
					d *= (lo - l) / l
					if i % w:
						p[i] -= d * 0.25
						p[i + 2] += d * 0.45
					else:
						p[i + 2] += d * 0.7
			for i in count:      # nenhum elo vira mais que o cone em volta do descanso dele
				var e := i % w
				if e == nl:
					continue
				var g := (goal[i + 1] - goal[i]).normalized()
				var d := p[i + 1] - p[i]
				var l := d.length()
				var x := d.dot(g)
				if x >= co[e] * l:
					continue
				var q := d - g * x
				var k := q.length()
				p[i + 1] = p[i] + (g if k < 1e-6 else g * co[e] + q * (si[e] / k)) * l
			for k in on.size():
				var i := on[k]
				var x := part_[k]
				var d := out[k]
				var l := deep[k] - d.dot(p[i].lerp(p[i + 1], x))
				if l <= 0.0:
					continue
				var y := 1.0 - x if i % w else 0.0
				l = minf(l, 0.02 * size_) / (x * x + y * y)
				if y > 0.0:
					p[i] += d * (l * y)
					hit[i] += d * y
				p[i + 1] += d * (l * x)
				hit[i + 1] += d * x
			for k in mini(2, a.size()):
				var o := a[k]
				var d := b[k] - o
				var dd := maxf(d.length_squared(), 1e-9)
				var all := c.all[k]
				var half := c.half[k]
				for i in count:
					var e := i % w
					if e == 0:
						continue
					var f := p[i] - o
					f -= d * clampf(f.dot(d) / dd, 0.0, 1.0)
					var l := f.length()
					var r := all[i] * size_
					if l < r and l > 1e-6:
						p[i] += f * ((r - l) / l)
					f = (p[i - 1] + p[i]) * 0.5 - o
					f -= d * clampf(f.dot(d) / dd, 0.0, 1.0)
					l = f.length()
					r = half[i] * size_
					if l < r and l > 1e-6:
						f *= (r - l) / l
						p[i] += f if e > 1 else f * 2.0
						if e > 1:
							p[i - 1] += f
		for i in count:
			if i % w == 0:
				continue
			var d := (p[i] - was[i]) / h - whole
			if hit[i].length_squared() > 1e-12:      # encosta e escorrega: o empurrao da roupa nao joga a tranca para o alto
				var g := hit[i].normalized()
				d = (d - g * d.dot(g)) * slide
			v[i] = whole + d.limit_length(most)
	n.p = p
	n.v = v
	c.p = cloth
	c.n = cn
	c.p0 = cloth.duplicate()
	c.a = a1
	c.b = b1
	c.goal = root1
	c.chin = chin1
	c.front = front1
	c.ua = ua
	_write(s, n, at, u)


# distancia de q ate a superficie feita pelas amostras perto dele (w, negativa: dentro; 9: nada perto) e o lado de fora ali. So conta a roupa virada
# para `side`, senao a face de dentro da gola joga a tranca na garganta
func _face(c: Coat, p1: PackedVector3Array, out: PackedVector3Array, list: PackedInt32Array, t: float, q: Vector3, side: Vector3, size_: float) -> Vector4:
	var any := side.length_squared() > 0.01
	var p0 := c.p0
	var best := 1e9
	var at := -1
	for k in list:
		if any and out[k].dot(side) < 0.25:
			continue
		var l := q.distance_squared_to(p0[k].lerp(p1[k], t))
		if l < best:
			best = l
			at = k
	if at < 0 or best > 0.01 * size_ * size_:
		return Vector4(0, 0, 0, 9)
	var rr := maxf(0.0016 * size_ * size_, 4.0 * best)
	var near := out[at]
	var m := Vector3.ZERO
	var d := 0.0
	var all := 0.0
	for k in list:
		var f := q - p0[k].lerp(p1[k], t)
		var l := f.length_squared() / rr
		if l >= 1.0 or out[k].dot(near) < 0.2:
			continue
		var g := (1.0 - l) * (1.0 - l)
		d += g * f.dot(out[k])
		m += out[k] * g
		all += g
	if all <= 0.0 or m.length_squared() < 1e-12:
		return Vector4(0, 0, 0, 9)
	m = m.normalized()
	return Vector4(m.x, m.y, m.z, d / all)


func _width(n: Net, size_: float) -> void:      # o pano dobra, mas nao estica
	var count := n.p.size()
	for c in n.nc - (0 if n.ring else 1):
		for e in range(1, n.nl + 1):
			var i := c * n.w + e
			var j := (i + n.w) % count
			var d := n.p[j] - n.p[i]
			var l := maxf(d.length(), 1e-6)
			var hi := n.give * n.wide[i] * size_
			var lo := 0.55 * n.wide[i] * size_
			if l > hi or l < lo:
				d *= (l - (hi if l > hi else lo)) / l * 0.5
				n.p[i] += d
				n.p[j] -= d


# capa e cabelo: cada ponto, e o meio de cada pedaco de pano entre dois, sai pelo lado mais perto
func _push(n: Net, a: PackedVector3Array, b: PackedVector3Array, size_: float) -> void:
	var p := n.p
	var w := n.w
	for k in a.size():
		var o := a[k]
		var at := k * p.size()
		var d := b[k] - o
		var dd := maxf(d.length_squared(), 1e-9)
		var reach := sqrt(dd) * 0.5 + n.most[k] * size_
		var centre := o + d * 0.5
		for c in n.nc:
			for e in range(1, n.nl + 1):
				var i := c * w + e
				var x := p[i]
				if x.distance_to(centre) > reach + n.long[i - 1] * size_ + n.wide[i] * size_ * 1.4:
					continue
				var r := n.all[at + i] * size_
				var f := x - o
				f -= d * clampf(f.dot(d) / dd, 0.0, 1.0)
				var l := f.length()
				if l < r and l > 1e-6:
					x += f * ((r - l) / l)
				r = n.above[at + i] * size_
				f = (x + p[i - 1]) * 0.5 - o
				f -= d * clampf(f.dot(d) / dd, 0.0, 1.0)
				l = f.length()
				if l < r and l > 1e-6:
					f *= (r - l) / l
					x += f if e > 1 else f * 2.0
					if e > 1:
						p[i - 1] += f
				if c + 1 < n.nc:
					r = n.side[at + i] * size_
					f = (x + p[i + w]) * 0.5 - o
					f -= d * clampf(f.dot(d) / dd, 0.0, 1.0)
					l = f.length()
					if l < r and l > 1e-6:
						f *= (r - l) / l
						x += f
						p[i + w] += f
				p[i] = x
	n.p = p


# saia: vista do meio da bacia, cada coluna fica por fora do que ha das pernas no lado dela, na altura do ponto ou acima: passado o joelho, o pano cai reto
func _legs(n: Net, a: PackedVector3Array, b: PackedVector3Array, mid: Vector3, away: PackedVector3Array, size_: float) -> void:
	var half := PI / n.nc
	var open := 1.0 / cos(half)
	var side := cos(2.0 * half)
	var p := n.p
	for k in a.size():
		var r := n.thick[k] * size_
		for s in 5:
			var q := a[k].lerp(b[k], s / 4.0)
			var x := q.x - mid.x
			var z := q.z - mid.z
			var far := sqrt(x * x + z * z)
			for c in n.nc:
				var u := away[c]
				var on_u := u.x * x + u.z * z
				if far >= r and on_u < far * side:      # a perna esta de outro lado
					continue
				var f := absf(atan2(u.x * z - u.z * x, on_u))
				var need := 0.0
				if far < r:      # a perna esta sob a bacia
					need = on_u + r
				elif f < half:
					need = (far + r) * (1.0 + (open - 1.0) * f / half)
				elif f < 2.0 * half:
					need = (far + r) * (open + (0.75 - open) * (f - half) / half)
				else:
					continue
				for e in range(1, n.nl + 1):
					var i := c * n.w + e
					var g := p[i]
					if q.y + r < g.y - 0.5 * n.long[i - 1] * size_:
						continue
					var on := u.x * (g.x - mid.x) + u.z * (g.z - mid.z)
					if on >= need:
						continue
					if need - on < 0.35:
						p[i] = g + u * (need - on)
					elif f < 2.0 * half:      # chute: sobe para cima da perna
						p[i] = Vector3(g.x + u.x * 0.35, maxf(g.y, q.y + r), g.z + u.z * 0.35)
	n.p = p


# dos pontos para os ossos: cada um gira para o proximo ponto, sem torcer
func _write(s: Skeleton3D, n: Net, at: Transform3D, up: Transform3D) -> void:
	var back := at.affine_inverse()
	for c in n.nc:
		var here := back * n.p[c * n.w]
		var hold := up
		var turn := up.basis.get_rotation_quaternion()
		for e in n.nl:
			var i := c * n.w + e
			var b := n.bones[c * n.nl + e]
			var own := n.turn[c * n.nl + e]
			var base := turn * own
			var way := (back * n.p[i + 1] - here).normalized()
			var q := (Quaternion(base * Vector3.UP, way) * base).normalized()
			turn = (q * own.inverse()).normalized()
			var g := Transform3D(Basis(q), here)
			var l := hold.affine_inverse() * g
			s.set_bone_pose_rotation(b, l.basis.get_rotation_quaternion())
			s.set_bone_pose_position(b, l.origin)
			hold = g
			here += way * n.long[i]
