extends SkeletonModifier3D
# Ajustes por cima da animacao: pes no chao de verdade (degrau, rampa), cabeca que olha, tronco que mira para cima e para baixo, e as pernas
# andando enquanto os bracos miram ou defendem.

var life: Node
var bone := {}
var lower := ""             # passo das pernas quando o tronco faz outra coisa
var step := 0.0
var mix := 0.0
var last := ""
var drop := [0.0, 0.0]
var hip := 0.0
var look := Vector2.ZERO
var tilt := 0.0
var legs: Array[int] = []
var upper := ""             # montado: o que o tronco e os bracos fazem, por cima do andamento
var upper_at := 0.0
var over := 0.0
var top := ""
var tracks := {}            # movimento -> [[osso, trilha]] do tronco para cima


func setup(names: Dictionary, s: Skeleton3D) -> void:      # o esqueleto vem de fora: ainda nao ha arvore
	for k in names:
		bone[k] = s.find_bone(names[k])
	for k in ["thigh_l", "shin_l", "foot_l", "thigh_r", "shin_r", "foot_r"]:
		legs.append(bone[k])
	for f in [bone.foot_l, bone.foot_r]:
		for c in s.get_bone_children(f):
			legs.append(c)


func _process_modification() -> void:
	var delta := get_physics_process_delta_time()
	var s := get_skeleton()
	if s == null or life == null or life.body == null or not bone.has("hips"):
		return
	_trunk(s, delta)
	_legs(s, delta)
	if life.mounted == null and not (life.body.get("car") and life.body.car.has_method("dismount") and life.body.car.phase != "walk"):
		_feet(s, delta)
	_eyes(s, delta)


func _trunk(s: Skeleton3D, delta: float) -> void:
	over = move_toward(over, 1.0 if upper != "" else 0.0, delta * 7.0)
	if upper != "":
		top = upper
	if over <= 0.0 or not life.names.has(top):
		return
	var a: Animation = life.player.get_animation(life.names[top])
	if not tracks.has(top):
		var mine := {}
		var next: Array = [bone.spine]
		while not next.is_empty():
			var b: int = next.pop_back()
			mine[String(s.get_bone_name(b))] = b
			next.append_array(Array(s.get_bone_children(b)))
		var list := []
		for i in a.get_track_count():
			var n := String(a.track_get_path(i).get_concatenated_subnames())
			if a.track_get_type(i) == Animation.TYPE_ROTATION_3D and mine.has(n):
				list.append([mine[n], i])
		tracks[top] = list
	for p in tracks[top]:
		s.set_bone_pose_rotation(p[0], s.get_bone_pose_rotation(p[0]).slerp(a.rotation_track_interpolate(p[1], upper_at), over))


func _legs(s: Skeleton3D, delta: float) -> void:
	mix = move_toward(mix, 1.0 if lower != "" else 0.0, delta * 6.0)
	if lower != "":
		last = lower
	if mix <= 0.0 or last == "" or not life.names.has(last):
		return
	var a: Animation = life.player.get_animation(life.names[last])
	var v := Vector2(life.body.velocity.x, life.body.velocity.z).length()
	step = fmod(step + delta * clampf(v / maxf(float(life.clips[last].get("speed", 1.0)), 0.1), 0.4, 1.6), a.length)
	for b in legs:
		for t in a.get_track_count():
			if a.track_get_type(t) == Animation.TYPE_ROTATION_3D and a.track_get_path(t).get_concatenated_subnames() == s.get_bone_name(b):
				s.set_bone_pose_rotation(b, s.get_bone_pose_rotation(b).slerp(a.rotation_track_interpolate(t, step), mix))
				break


func _feet(s: Skeleton3D, delta: float) -> void:      # so parado ou devagar, no chao
	var body: CharacterBody3D = life.body
	var on: bool = body.is_on_floor() and life.state in ["free", "block", "aim"] and Vector2(body.velocity.x, body.velocity.z).length() < 2.6
	var space := body.get_world_3d().direct_space_state
	var want := [0.0, 0.0]
	var place := s.global_transform
	if on:
		for i in 2:
			var p: Vector3 = place * s.get_bone_global_pose(bone.foot_l if i == 0 else bone.foot_r).origin
			var q := PhysicsRayQueryParameters3D.create(Vector3(p.x, body.global_position.y + 0.45, p.z), Vector3(p.x, body.global_position.y - 0.4, p.z))
			q.exclude = [body.get_rid()]
			var hit := space.intersect_ray(q)
			if not hit.is_empty():
				want[i] = clampf(hit.position.y - body.global_position.y, -0.28, 0.35)
	var soft := 1.0 - exp(-14.0 * delta)
	for i in 2:
		drop[i] = lerpf(drop[i], want[i], soft)
	hip = lerpf(hip, minf(minf(want[0], want[1]), 0.0), soft)
	if absf(drop[0]) + absf(drop[1]) + absf(hip) < 0.004:
		return
	var up := place.basis.inverse() * Vector3.UP
	var feet := [s.get_bone_global_pose(bone.foot_l), s.get_bone_global_pose(bone.foot_r)]
	var h := s.get_bone_global_pose(bone.hips)
	h.origin += up * hip
	_put(s, bone.hips, h)
	for i in 2:
		_leg(s, "l" if i == 0 else "r", feet[i].origin + up * drop[i], feet[i].basis)


func _put(s: Skeleton3D, b: int, g: Transform3D) -> void:
	var p := s.get_bone_parent(b)
	var l := (s.get_bone_global_pose(p).affine_inverse() if p >= 0 else Transform3D.IDENTITY) * g
	s.set_bone_pose_position(b, l.origin)
	s.set_bone_pose_rotation(b, l.basis.get_rotation_quaternion())


func _turn(s: Skeleton3D, b: int, q: Quaternion) -> void:      # gira o osso no espaco do esqueleto, sem sair do lugar
	var g := s.get_bone_global_pose(b)
	var p := s.get_bone_parent(b)
	var parent := s.get_bone_global_pose(p).basis.get_rotation_quaternion() if p >= 0 else Quaternion.IDENTITY
	s.set_bone_pose_rotation(b, parent.inverse() * q * g.basis.get_rotation_quaternion())


func _leg(s: Skeleton3D, side: String, to: Vector3, sole: Basis) -> void:
	var a: int = bone["thigh_" + side]
	var b: int = bone["shin_" + side]
	var c: int = bone["foot_" + side]
	var pa := s.get_bone_global_pose(a).origin
	var pb := s.get_bone_global_pose(b).origin
	var pc := s.get_bone_global_pose(c).origin
	var l1 := pa.distance_to(pb)
	var l2 := pb.distance_to(pc)
	var d := clampf(pa.distance_to(to), absf(l1 - l2) + 0.01, (l1 + l2) * 0.998)
	var axis := (pb - pa).cross(pc - pb)      # o joelho dobra no plano em que ja esta
	if axis.length() < 0.0001:
		axis = s.get_bone_global_pose(bone.hips).basis.x
	axis = axis.normalized()
	var bend := acos(clampf((l1 * l1 + l2 * l2 - d * d) / (2.0 * l1 * l2), -1, 1))
	var was := PI - (pb - pa).angle_to(pc - pb)
	_turn(s, b, Quaternion(axis, was - bend))
	pc = s.get_bone_global_pose(c).origin
	var from := (pc - pa).normalized()
	var want := (to - pa).normalized()
	if from.dot(want) < 0.99999:
		_turn(s, a, Quaternion(from, want))
	var g := s.get_bone_global_pose(c)
	_turn(s, c, sole.get_rotation_quaternion() * g.basis.get_rotation_quaternion().inverse())


func _eyes(s: Skeleton3D, delta: float) -> void:
	var body: CharacterBody3D = life.body
	var want := Vector2.ZERO
	var pitch := 0.0
	if life.state in ["free", "block"] and life.foe and is_instance_valid(life.foe):
		var d: Vector3 = body.global_transform.affine_inverse() * (life.foe.global_position + Vector3.UP * 1.5) - Vector3(0, float(life.facts.who.tall) * 0.92, 0)
		var yaw := atan2(-d.x, -d.z)
		if absf(yaw) < 1.7 and d.length() < 14.0:
			want = Vector2(clampf(yaw, -1.0, 1.0), clampf(atan2(d.y, Vector2(d.x, d.z).length()), -0.4, 0.5))
	if life.state == "aim" and life.goal != Vector3.ZERO:
		var m: Vector3 = life.goal - life.muzzle()
		pitch = clampf(atan2(m.y, Vector2(m.x, m.z).length()), -0.8, 0.9)
	var soft := 1.0 - exp(-7.0 * delta)
	look = look.lerp(want, soft)
	tilt = lerpf(tilt, pitch, soft)
	var inv := s.global_basis.inverse()
	var right := (inv * body.global_basis.x).normalized()
	var up := (inv * Vector3.UP).normalized()
	if absf(tilt) > 0.005:
		for b in [bone.spine, bone.chest]:
			_turn(s, b, Quaternion(right, tilt * 0.5))
	if look.length() > 0.005:
		_turn(s, bone.neck, Quaternion(up, look.x * 0.45) * Quaternion(right, look.y * 0.4))
		_turn(s, bone.head, Quaternion(up, look.x * 0.4) * Quaternion(right, look.y * 0.4))
