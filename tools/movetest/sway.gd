extends SceneTree
# As contas do pano em Godot (scripts/sway.gd) contra o rastro que sway.mjs gravou, num projeto feito pelo katana:
# godot --headless --path <projeto>/godot --script <repositorio>/tools/movetest/sway.gd -- rastro.json

func q(a: Array) -> Quaternion:
	return Quaternion(a[0], a[1], a[2], a[3]).normalized()

func v(a: Array) -> Vector3:
	return Vector3(a[0], a[1], a[2])

func _init() -> void:
	await process_frame      # so na arvore o esqueleto refaz as poses globais
	var t: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(OS.get_cmdline_user_args()[0]))
	var s := Skeleton3D.new()
	root.add_child(s)
	for i in t.names.size():
		s.add_bone(t.names[i] if t.names[i] != "" else "node%d" % i)
	for i in t.names.size():
		s.set_bone_parent(i, int(t.up[i]))
	var g := func(P: Variant, Q: Variant) -> Transform3D: return Transform3D(Basis(q(Q)), v(P))
	for i in t.names.size():
		var m: Transform3D = g.call(t.rest.P[i], t.rest.Q[i])
		if t.up[i] >= 0:
			m = g.call(t.rest.P[int(t.up[i])], t.rest.Q[int(t.up[i])]).affine_inverse() * m
		s.set_bone_rest(i, m)
	s.reset_bone_poses()
	var w: SkeletonModifier3D = load("res://scripts/sway.gd").new()
	if not w.setup(s, null, t.coat if t.get("coat") else {}):
		print("no cloth bones")
		quit(1)
		return
	var far := 0.0
	var each := PackedFloat32Array()
	var early := 0.0
	var spent := 0
	var deep := range(t.used.size())      # o pai antes do filho, senao por o pai no lugar move o filho ja posto
	var level := func(k: int) -> int:
		var l := 0
		var b := int(t.used[k])
		while t.up[b] >= 0:
			b = int(t.up[b])
			l += 1
		return l
	deep.sort_custom(func(a: int, b: int) -> bool: return level.call(a) < level.call(b))
	for f in t.frames:
		for k in deep:
			s.set_bone_global_pose(int(t.used[k]), g.call(f.P[k], f.Q[k]))
		var a := Time.get_ticks_usec()
		w.step(s, 1.0 / 60.0, Transform3D(Basis(q(f.turn)), v(f.at)), v(f.wind), f.floor)
		spent += Time.get_ticks_usec() - a
		var now := 0.0
		for k in t.used.size():
			now = maxf(now, s.get_bone_global_pose(int(t.used[k])).origin.distance_to(v(f.outP[k])))
		far = maxf(far, now)
		if f.name == "stand":
			early = far
		each.append(now)
	each.sort()
	# 32 bits contra 64: uma dobra que cai para o outro lado separa os dois por um tempo; vale o comeco, e que voltem a se encontrar
	print("Godot: %d frames, at most %.2f mm from the JavaScript while standing, half of all within %.2f mm, at most %.0f mm; %.3f ms a frame" % [t.frames.size(), 1000.0 * early, 1000.0 * each[each.size() / 2], 1000.0 * far, spent / 1000.0 / t.frames.size()])
	w.free()
	s.free()
	quit(0 if early < 0.01 and each[each.size() / 2] < 0.1 else 1)
