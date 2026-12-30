extends SceneTree
# O jogador manca ou patina? Anda, corre e anda armado como quem aperta as teclas, e mede os ossos ja prontos para a tela, no mundo: quanto tempo cada pe
# fica no chao, se os dois ficam o mesmo tanto, e se o pe apoiado escorrega. Dentro de um jogo montado:
#   godot --headless --fixed-fps 60 --path <jogo> --script <este arquivo> [-- pasta]      com pasta (e tela), fotografa a passada de lado e de frente

var main: Node
var ok := 0
var bad := 0
var out := ""
var rows: Array = []
var on := false
var frame := -1


func check(what: String, good: bool, seen: Variant = "") -> void:
	ok += int(good)
	bad += int(not good)
	print("%s %s  %s" % ["ok  " if good else "FAIL", what, seen])


func wait(n: int) -> void:
	for i in n:
		await physics_frame


func key(k: Key, down: bool) -> void:
	var e := InputEventKey.new()
	e.physical_keycode = k
	e.keycode = k
	e.pressed = down
	Input.parse_input_event(e)


func _seen() -> void:
	if not on:
		return
	var l: Node = main.player.life
	var s: Skeleton3D = l.skeleton
	var row := [main.player.global_position]
	for f in ["foot_l", "foot_r"]:
		var b: int = l.touch.bone[f]
		row.append(s.global_transform * s.get_bone_global_pose(s.get_bone_children(b)[0]).origin)      # a bola do pe
	if Engine.get_physics_frames() == frame:      # o esqueleto pode avisar duas vezes no mesmo passo: vale a ultima
		rows.pop_back()
	frame = Engine.get_physics_frames()
	rows.append(row)


func _line() -> float:      # o rumo com mais chao livre e plano
	var p: Vector3 = main.player.global_position
	var space: PhysicsDirectSpaceState3D = main.player.get_world_3d().direct_space_state
	var best := 0.0
	var far := -1.0
	for i in 48:
		var yaw := TAU * i / 48.0
		var d := Vector3(-sin(yaw), 0, -cos(yaw))
		var free := 0.0
		for k in range(1, 45):
			var at := p + d * k * 0.5
			var q := PhysicsRayQueryParameters3D.create(at + Vector3.UP * 1.2, at + Vector3.DOWN * 0.6)
			q.exclude = [main.player.get_rid()]
			var hit := space.intersect_ray(q)
			var wall := PhysicsRayQueryParameters3D.create(p + Vector3.UP * 0.5, at + Vector3.UP * 0.5)
			wall.exclude = [main.player.get_rid()]
			if hit.is_empty() or absf(hit.position.y - p.y) > 0.03 + 0.004 * k or not space.intersect_ray(wall).is_empty():
				break
			free = k * 0.5
		if free > far:
			far = free
			best = yaw
	print("free ground: %.1f m" % far)
	return best


func measure(what: String, fast: bool, seconds: float, shots := "") -> void:
	var p: Node3D = main.player
	var home := p.global_position
	p.pivot.rotation.y = _line()
	key(KEY_SHIFT, fast)
	key(KEY_W, true)
	await wait(55)
	rows.clear()
	frame = -1
	on = true
	var eye: Camera3D
	if shots != "" and out != "":
		eye = Camera3D.new()
		eye.fov = 32
		root.add_child(eye)
		var front := -p.global_basis.z
		for view in 2:
			eye.current = true
			for i in 8:
				var from := front.cross(Vector3.UP) if view == 0 else front
				eye.global_position = p.global_position + from * 4.2 + Vector3.UP * 1.0
				eye.look_at(p.global_position + Vector3.UP * 0.9)
				await wait(4)
				eye.global_position = p.global_position + from * 4.2 + Vector3.UP * 1.0
				await RenderingServer.frame_post_draw
				root.get_texture().get_image().save_jpg(out.path_join("%s-%s-%d.jpg" % [shots, "side" if view == 0 else "front", i]), 0.9)
		p.eye.current = true
		eye.queue_free()
	else:
		await wait(int(seconds * 60))
	on = false
	var clip: String = p.life.now
	var rate: float = p.life.player.speed_scale * p.life.player.get_playing_speed() / maxf(p.life.player.speed_scale, 0.01)
	key(KEY_W, false)
	key(KEY_SHIFT, false)
	var share := [0.0, 0.0]
	var slide := [0.0, 0.0]
	var cycle: float = p.life.player.get_animation(p.life.player.current_animation).length / maxf(rate, 0.01) * 60.0
	rows.resize(mini(rows.size(), int(round(floorf((rows.size() - 1) / cycle) * cycle)) + 1))      # so passadas inteiras
	var n := rows.size()
	var went: float = rows[0][0].distance_to(rows[-1][0]) / ((n - 1) / 60.0)
	# apoiado = o pe quase parado no mundo. A altura nao serve: a rua sobe e desce mais que o pe
	for f in 2:
		var pace: Array = []
		for i in range(1, n - 1):
			var d: Vector3 = rows[i + 1][f + 1] - rows[i - 1][f + 1]
			pace.append(Vector2(d.x, d.z).length() * 30.0)
		var down := 0
		var sum := 0.0
		var many := 0
		for i in pace.size():
			if pace[i] < went * 0.35:
				down += 1
				if i > 1 and i < pace.size() - 2 and pace[i - 2] < went * 0.35 and pace[i + 2] < went * 0.35:
					sum += pace[i]
					many += 1
		share[f] = float(down) / pace.size()
		slide[f] = sum / maxi(many, 1)
	var ahead: Vector3 = (rows[-1][0] - rows[0][0]).normalized()
	var behind := 0.0      # quem manca leva um pe sempre atras do outro
	for r in rows:
		behind += (r[1] - r[2]).dot(ahead) / n
	print("%s: clip %s x%.2f at %.2f m/s; one foot ahead of the other %.0f mm on average; foot down L %.0f%% R %.0f%%; slides L %.3f R %.3f m/s" % [what, clip, rate, went, absf(behind) * 1000, share[0] * 100, share[1] * 100, slide[0], slide[1]])
	if out == "":
		check(what + ": no leg stays behind", absf(behind) < 0.03, behind)
		check(what + ": both feet stay down the same time", absf(share[0] - share[1]) < 0.05, "%.2f %.2f" % share)
		check(what + ": the planted foot does not slide", maxf(slide[0], slide[1]) < 0.12 * maxf(went, 1.0), "%.3f %.3f" % slide)
		check(what + ": the pace of the legs is human", rate > 0.8 and rate < 1.35, rate)
	await wait(40)
	p.global_position = home
	p.velocity = Vector3.ZERO
	await wait(20)


func _initialize() -> void:
	var a := OS.get_cmdline_user_args()
	out = a[0] if not a.is_empty() else ""
	if out != "":
		DirAccess.make_dir_recursive_absolute(out)
	main = load("res://main.tscn").instantiate()
	main.testing = true
	root.add_child(main)
	await wait(5)
	main.start(false)
	await wait(60)
	main.lines.clear()
	main.choosing = false
	main.hud.close_talk()
	var l: Node = main.player.life
	if l and l.skeleton == null:      # sem tela o jogo nao carrega o modelo: aqui ele e preciso
		main.player._show(main.player.id, main.player.info)
		l._dress(main.player.model)
		await wait(5)
	if l == null or l.skeleton == null:
		print("no person with a skeleton on the screen")
		quit(1)
		return
	l.skeleton.skeleton_updated.connect(_seen)
	await measure("walk", false, 4.0, "walk")
	await measure("run", true, 2.0, "run")
	for w in l.arms:
		if l.arms[w].kind != "melee":
			continue
		l.equip(w)
		await wait(150)
		await measure("walk with " + w, false, 4.0, "walk-" + w)
		break
	print("walk: %d ok, %d failed" % [ok, bad])
	quit(0 if bad == 0 else 1)
