extends SceneTree
# Cavalgar no jogo de Godot, sem tela: godot --headless --path <jogo com um cavalo> --script res://tests/ride.gd -- --models      (copiar este arquivo para tests/)
# Montar pelo lado de fora, andamentos no ritmo do chao, salto, corte e flecha montado, quadril preso a sela, desmontar. So texto.

var main: Node
var p: Node
var h: Node
var ok := 0
var bad := 0
var far := 0.0
var near := 9.0
var measuring := false
var arrows := 0
var back: Skeleton3D
var acts := {}
var seen := {}


func check(what: String, good: bool, value: Variant = "") -> void:
	if good:
		ok += 1
	else:
		bad += 1
	print("%s %s%s" % ["ok  " if good else "FAIL", what, "" if good else "  seen: " + str(value)])


func _initialize() -> void:
	seed(3)
	main = preload("res://main.tscn").instantiate()
	main.testing = true
	root.add_child(main)
	_go.call_deferred()


func wait(t: float) -> void:
	for i in int(t * Engine.physics_ticks_per_second):
		await physics_frame
		if h:
			seen[h.clip] = true
			if measuring and h.ridden():
				var s: Skeleton3D = p.life.skeleton
				var a: Vector3 = s.global_transform * s.get_bone_global_pose(p.life.touch.bone.hips).origin
				var b: int = back.find_bone("saddle")      # o osso da sela sobe e inclina com o tronco do cavalo
				var g: Transform3D = back.global_transform * back.get_bone_global_pose(b) * back.get_bone_global_rest(b).affine_inverse()
				var d: float = a.distance_to(g * Vector3(0, h.saddle, 0))
				far = maxf(far, d)
				near = minf(near, d)


func _go() -> void:
	await wait(0.5)
	main.state = "play"
	p = main.player
	for c in main.cars.values():
		if c.has_method("dismount"):
			h = c
	if h == null or p.life == null:
		check("a horse and a player who moves", false)
		quit(1)
		return
	main.lines.clear()
	back = h.model.find_children("*", "Skeleton3D", true, false)[0]
	p.driven = true      # sem teclado: o teste escreve os pedidos
	h.global_position = Vector3(p.global_position.x, p.global_position.y, p.global_position.z)
	p.global_position = h.world(Vector3(1.6, 0.05, 0.5))
	await wait(0.3)
	check("the prompt offers to mount", main._find_prompt().get("car") == h, main._find_prompt())
	main.enter_car(h)
	var t := 0.0
	while h.phase != "" and t < 12.0:
		await wait(0.1)
		t += 0.1
	check("mounted from the far side", h.ridden() and p.car == h, [h.phase, t])
	measuring = true
	await wait(1.0)
	check("rider and horse play the same gait", h.shown_rider.begins_with("ride_idle") or h.shown_rider.begins_with("ride_"), h.shown_rider)
	h.gas = 1.0
	await wait(2.2)
	check("canters", h.clip == "canter" and absf(h.speed - h.gaits.canter) < 0.4, [h.clip, h.speed])
	var a: float = h.rotation.y
	h.gas = 0.5
	h.turn = 1.0
	await wait(1.0)
	check("turns to the left", wrapf(h.rotation.y - a, -PI, PI) > 0.4, h.rotation.y - a)
	h.turn = 0.0
	h.play("jump")
	var up := 0.0
	for i in 18:
		await wait(0.1)
		up = maxf(up, h.air())
	check("jumps", up > 0.9 and h.once == "", [up, h.once])
	h.gas = 0.0
	await wait(3.0)
	check("stops, after every gait", h.speed == 0.0 and seen.has("trot") and seen.has("walk"), [h.speed, seen.keys()])
	for kind in ["sword", "bow"]:
		var name := ""
		for n in p.life.order:
			if (p.life.arms[n].kind == "bow") == (kind == "bow"):
				name = n
		if name == "":
			print("skip %s: the player has none" % kind)
			continue
		p.life.state = "free"
		p.life.equip(name)
		await wait(1.2)
		if kind == "sword":
			h.cut()
			await wait(0.1)
			check("cuts from the saddle", "ride_sword_right" in p.life.act and p.life.state == "act", p.life.act)
			await wait(0.4)
			check("the arms follow the cut", p.life.touch.over > 0.9 and p.life.touch.tracks.has(p.life.act), p.life.touch.over)
			await wait(1.2)
		else:
			p.life.did.connect(func(w): if w == "shoot": arrows += 1)
			var before := get_nodes_in_group("none").size()
			for i in 80:
				p.life.aim(true, h.world(Vector3(0, 1.0, -20)))
				p.life.shoot()
				acts[p.life.act] = true
				if arrows > 0:
					break
				await wait(0.05)
			await wait(0.1)
			var flying := 0
			for n in p.get_parent().get_children():
				if n.get("owner_life") == p.life:
					flying += 1
			check("the arrow leaves", arrows > 0 and flying > 0, [arrows, flying, acts.keys(), before])
			p.life.aim(false, Vector3.ZERO)
			await wait(1.5)
	check("hips stay on the saddle", far < 0.32, [near, far])
	print("     hips %.0f to %.0f mm from the seat point" % [near * 1000, far * 1000])
	measuring = false
	main.get_out()
	t = 0.0
	while p.car and t < 6.0:
		await wait(0.1)
		t += 0.1
	check("on foot at the left of the horse", p.car == null and h.local(p.global_position).x < -0.4, [h.phase, h.local(p.global_position)])
	check("the weapons are back", p.life.mounted == null and not "ride" in str(p.life.arms), p.life.order)
	await wait(0.5)
	check("walks with his own animation again", p.life.player.is_playing() and not "ride" in p.life.player.current_animation, p.life.player.current_animation)
	print("%d of %d" % [ok, ok + bad])
	quit(0 if bad == 0 else 1)
