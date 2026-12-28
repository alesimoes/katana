# Confere um .glb do motiontest no Godot: godot --headless --script tools/motiontest/godot_check.gd -- <arquivo.glb>
# Carrega pelo importador do proprio motor, toca cada animacao de marcha e mede se o pe apoiado anda para tras com a
# velocidade declarada em extras (isto e: fica parado no mundo quando o personagem anda nessa velocidade).
extends SceneTree

func _initialize() -> void:
	await process_frame
	var path := OS.get_cmdline_user_args()[0]
	var doc := GLTFDocument.new()
	var st := GLTFState.new()
	if doc.append_from_file(path, st) != OK:
		print("FAIL could not load ", path)
		quit(1)
		return
	var scene := doc.generate_scene(st, 240.0)	# o padrao reamostra a 30 quadros/s: pouco para um galope de 0,24 s
	root.add_child(scene)
	var sk: Skeleton3D = scene.find_children("*", "Skeleton3D", true, false)[0]
	var ap: AnimationPlayer = scene.find_children("*", "AnimationPlayer", true, false)[0]
	var bad := 0
	print(path.get_file(), ": ", sk.get_bone_count(), " bones, animations ", ap.get_animation_list())
	for a in st.json["animations"]:
		var ex: Dictionary = a["extras"]
		if ex["contacts"].is_empty():
			continue
		var length: float = ap.get_animation(a["name"]).length
		ap.play(a["name"])
		for c in ex["contacts"]:
			var b := sk.find_bone(c["bone"])
			var worst := 0.0
			for k in 4:	# depois que o pe humano rolou do calcanhar para a planta, antes da saida
				var t: float = float(c["time"]) + length * (0.13 + 0.01 * k)
				var z: Array[Vector3] = []
				for d in [0.0, 0.01]:
					ap.seek(fposmod(t + d * length, length), true)
					z.append((sk.global_transform * sk.get_bone_global_pose(b)).origin)
				var v: float = (z[0].z - z[1].z) / (0.01 * length)
				worst = maxf(worst, absf(v / float(ex["speed"]) - 1.0))
			if worst > 0.1:
				bad += 1
				print("FAIL ", a["name"], " ", c["bone"], ": foot speed differs ", snappedf(worst * 100, 0.1), "%")
	print("godot check: ", "ok" if bad == 0 else "FAILED")
	quit(1 if bad else 0)
