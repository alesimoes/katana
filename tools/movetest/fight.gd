extends SceneTree
# As regras da luta, num chao vazio e sem tela (docs/studio/motion.md). Uso, dentro de um jogo montado com pessoas vivas:
#   godot --headless --path <jogo> --script <este arquivo> -- <quem bate> <quem apanha> [<quem atira com arco> <com besta> [<com arma de fogo>]]

const Mover := preload("res://scripts/mover.gd")
const STEP := 1.0 / 60.0
const PUNCH := "overhand"

class Fighter extends "res://scripts/mover.gd":
	var health := 100.0
	var down := false
	var want := Vector3.ZERO
	var pace := 0.0
	func wound(x: float) -> void:
		health -= x
		if health <= 0.0 and not down:
			down = true
			life.die()
	func _physics_process(delta: float) -> void:
		walk(want, pace, delta)

var world: Node3D
var ok := 0
var bad := 0


func check(what: String, good: bool, seen: Variant = "") -> void:
	if good:
		ok += 1
		print("ok   ", what)
	else:
		bad += 1
		print("FAIL ", what, "  seen: ", seen)


func person(id: String, at: Vector3, yaw: float, side: String) -> Fighter:
	var f := Fighter.new()
	f.build(id, {"model": false}, false)
	f.position = at
	world.add_child(f)
	f.rotation.y = yaw
	f.life.side = side
	return f


func empty() -> void:
	if world:
		world.queue_free()
		await process_frame
	world = Node3D.new()
	root.add_child(world)
	var floor_ := StaticBody3D.new()
	var shape := CollisionShape3D.new()
	shape.shape = WorldBoundaryShape3D.new()
	floor_.add_child(shape)
	world.add_child(floor_)


func wait(time: float) -> void:
	for i in int(ceil(time / STEP)):
		await physics_frame


func pair(a: String, b: String, gap: float) -> Array:      # a olha para -Z, b esta la e olha de volta
	await empty()
	var p := person(a, Vector3.ZERO, 0.0, "player")
	var q := person(b, Vector3(0, 0, -gap), PI, "foe")
	await wait(0.2)
	return [p, q]


func swing(p: Fighter, clip: String, foe: Node3D = null) -> void:
	p.life.foe = foe
	p.life.state = "free"
	p.life.stamina = 100.0
	p.life._swing(clip)
	await wait(float(p.life.clips[clip].time) + 0.1)


func _initialize() -> void:
	seed(3)
	var a := OS.get_cmdline_user_args()
	await process_frame
	await _hands(a[0], a[1])
	if a.size() > 3:
		await _shots(a[2], a[1], false)
		await _shots(a[3], a[1], true)
	if a.size() > 4:
		await _guns(a[4], a[1])
	print("fight: %d of %d" % [ok, ok + bad])
	quit(1 if bad else 0)


func _hands(a: String, b: String) -> void:
	var clips: Dictionary = JSON.parse_string(FileAccess.get_file_as_string("res://data/motion/%s.json" % a)).motion
	for c in clips:      # cada golpe acerta quem esta ao alcance e nao acerta quem esta longe
		if not clips[c].has("hit") or c == "attack" or clips[c].hit.part == "weapon":
			continue
		var h: Dictionary = clips[c].hit
		var moved: float = clips[c].travel[-1][1] if clips[c].has("travel") else 0.0
		var r: Array = await pair(a, b, maxf(0.62, float(h.reach) * 0.9 + maxf(0.0, moved) * 0.5))
		await swing(r[0], c)
		check("%s hits at its reach" % c, r[1].health < 100.0, r[1].health)
		r = await pair(a, b, float(h.reach) + absf(moved) + 1.2)
		await swing(r[0], c)
		check("%s misses from far" % c, r[1].health == 100.0, r[1].health)
	var r: Array = await pair(a, b, 0.7)
	await swing(r[0], PUNCH)
	var open: float = 100.0 - r[1].health
	r = await pair(a, b, 0.7)
	r[1].life.block(true)
	await wait(0.4)
	await swing(r[0], PUNCH)
	var shut: float = 100.0 - r[1].health
	check("a block takes most of a punch", shut < open * 0.5 and open > 0.0, [open, shut])
	r = await pair(a, b, 0.7)
	r[1].rotation.y = 0.0
	r[1].life.block(true)
	await wait(0.4)
	await swing(r[0], PUNCH)
	check("a block does not cover the back", 100.0 - r[1].health > shut + 1.0, 100.0 - r[1].health)
	r = await pair(a, b, 0.7)
	r[0].life._swing(PUNCH)
	await wait(float(clips[PUNCH].hit.at[0]) - 0.08)
	r[1].life.block(true)
	await wait(0.2)
	check("a block at the last moment turns the blow", r[1].health == 100.0 and r[0].life.state == "stun", [r[1].health, r[0].life.state])
	r = await pair(a, b, 1.0)
	if r[1].life.clips.has("cocorinha"):      # parado no fundo da cocorinha, sem a protecao da esquiva
		r[1].life._start("cocorinha", "stun")
		r[1].life.span = 99.0
		r[1].life.t = 50.0
		await swing(r[0], "cross")
		check("a punch at the head passes over who is down on his heels", r[1].health == 100.0, r[1].health)
	r = await pair(a, b, 0.75)
	await swing(r[0], "sweep" if clips.has("sweep") else "low_kick")
	if clips.has("sweep"):
		check("a sweep takes him down", r[1].life.state == "down" or r[1].life.act == "get_up", [r[1].life.state, r[1].life.act])
		await wait(4.0)
		check("he gets up", r[1].life.state == "free", r[1].life.state)
	r = await pair(a, b, 0.8)
	r[0].life._swing(PUNCH)
	await wait(float(clips[PUNCH].hit.at[0]) - 0.12)
	r[1].life.dodge(r[1].global_basis.z)
	await wait(0.5)
	check("a dodge in time", r[1].health == 100.0, r[1].health)
	r = await pair(a, b, 0.8)
	var said := []
	r[0].life.did.connect(func(w): said.append(w))
	for i in 90:
		if i % 8 == 0:
			r[0].life.attack(false, r[1])
		await physics_frame
	check("a combo: more than one blow without waiting", said.count("attack") >= 2, said)
	check("blows tire", r[0].life.stamina < 100.0, r[0].life.stamina)
	r = await pair(a, b, 0.8)
	r[1].life.side = "player"
	await swing(r[0], PUNCH)
	check("the same side is not hurt", r[1].health == 100.0, r[1].health)
	for w in JSON.parse_string(FileAccess.get_file_as_string("res://data/motion/%s.json" % a)).life.weapons:      # cada golpe de cada arma, com ela na mao
		for c in w.attacks:
			r = await pair(a, b, 0.62)
			r[0].life.equip(w.name)
			await wait(2.0)
			var h: Dictionary = clips[c].hit
			var moved: float = clips[c].travel[-1][1] if clips[c].has("travel") else 0.0
			r[1].position.z = -maxf(0.62, float(h.reach) * 0.9 + maxf(0.0, moved) * 0.5)
			await wait(0.1)
			await swing(r[0], c, r[1])
			check("%s, %s" % [w.name, c], r[0].life.held.get("name", "") == w.name and r[1].health < 100.0, [r[0].life.held.get("name", ""), r[1].health])
	if r[0].life.arms.has("knife"):
		r = await pair(a, b, 6.0)
		r[0].life.equip("knife")
		await wait(2.0)
		r[0].life.foe = r[1]
		r[0].life.throw()
		await wait(2.0)
		check("a thrown knife hits and leaves the hand", r[1].health < 100.0 and r[0].life.held.is_empty(), [r[1].health, r[0].life.held.get("name", "")])
	r = await pair(a, b, 3.0)
	for x in r:
		x.life.order.clear()
	for i in 60 * 40:      # os dois lutam sozinhos, de maos vazias, ate um cair
		for k in 2:
			if r[k].down or r[1 - k].down:
				continue
			var d: Vector3 = r[1 - k].global_position - r[k].global_position
			var plan: Array = r[k].life.fight(r[1 - k], d.length(), 4.0, STEP, d.normalized())
			r[k].want = plan[0]
			r[k].pace = plan[1]
		await physics_frame
	check("left alone, two people fight until one falls", r[0].down or r[1].down, [r[0].health, r[1].health])
	r = await pair(a, b, 0.8)
	r[1].wound(500.0)
	await wait(3.0)
	check("he falls and stays", r[1].life.state == "dead" and r[1].life.shape()[2].y < 0.6, [r[1].life.state, r[1].life.shape()])


func _shots(a: String, b: String, bolt: bool) -> void:
	var name := "crossbow" if bolt else "bow"
	for far in [6.0, 18.0, 35.0]:
		var r: Array = await pair(a, b, far)
		var s: Node = r[0].life
		s.equip(name)
		await wait(2.0)
		var at: Vector3 = r[1].global_position + Vector3.UP * 1.1
		var limit := 0
		while not s.ready_to_shoot() and limit < 600:
			s.aim(true, at)
			limit += 1
			await physics_frame
		s.shoot()
		await wait(0.2 + far / 20.0)
		check("%s hits at %d m" % [name, far], r[1].health < 100.0, r[1].health)
		if far < 7.0:
			check("%s is empty after the shot" % name, not s.loaded and not s.ready_to_shoot(), s.state)
			var t := 0.0
			while not s.ready_to_shoot() and t < 12.0:
				s.aim(true, at)
				t += STEP
				await physics_frame
			check("%s is ready again after the time of the hands" % name, t < 12.0 and (t > 2.0 if bolt else t > 0.5), t)
	var r: Array = await pair(a, b, 18.0)
	var s: Node = r[0].life
	s.equip(name)
	await wait(2.0)
	var wall := StaticBody3D.new()
	var box := CollisionShape3D.new()
	box.shape = BoxShape3D.new()
	box.shape.size = Vector3(4, 4, 0.3)
	wall.add_child(box)
	world.add_child(wall)
	wall.global_position = Vector3(0, 2, -9)
	for i in 600:
		s.aim(true, r[1].global_position + Vector3.UP * 1.1)
		if s.ready_to_shoot():
			break
		await physics_frame
	s.shoot()
	await wait(1.5)
	check("a wall stops the shot of the %s" % name, r[1].health == 100.0 and wall.get_child_count() == 2, [r[1].health, wall.get_child_count()])


func _guns(a: String, b: String) -> void:      # cada arma de fogo que a pessoa tem: acerta, gasta o tambor, recarrega
	for name in ["pistol", "revolver", "rifle", "shotgun", "machinegun"]:
		var r: Array = await pair(a, b, 9.0)
		var s: Node = r[0].life
		if not s.arms.has(name):
			continue
		s.equip(name)
		await wait(2.0)
		var at: Vector3 = r[1].global_position + Vector3.UP * 1.1
		var limit := 0
		while not s.ready_to_shoot() and limit < 600:
			s.aim(true, at)
			limit += 1
			await physics_frame
		var full: int = s.left()
		check("%s comes loaded" % name, full == int(s.held.rounds) and limit < 600, [full, limit])
		s.shoot()
		await wait(0.6)
		check("%s hits at 9 m and spends one round" % name, r[1].health < 100.0 and s.left() == full - 1, [r[1].health, s.left()])
		check("%s stays aimed after the shot" % name, s.state in ["aim", "act"], s.state)
		s.aim(false, at)      # o dedo soltou: nao sai mais nada
		await wait(1.5)
		var out := world.get_child_count()
		await wait(1.0)
		check("%s stops when the trigger is let go" % name, s.state == "free" and s.left() == full - 1 and world.get_child_count() <= out, [s.state, s.left(), world.get_child_count(), out])
		var shots := 1
		var t := 0.0
		r[1].position = Vector3(0, 0, 40)
		while s.left() > 0 and t < 120.0:
			s.aim(true, at)
			if s.shoot():
				shots += 1
			t += STEP
			await physics_frame
		check("%s empties with its rounds" % name, shots == full, [shots, full])
		if s.held.has("rate"):
			check("%s goes on by itself" % name, t < full * (float(s.held.rate) + 0.06), t)
		await wait(0.2)
		check("%s does not shoot empty" % name, not s.shoot(), s.state)
		t = 0.0
		while s.left() <= 0 and t < 30.0:
			s.aim(true, at)
			t += STEP
			await physics_frame
		check("%s reloads by the hands" % name, s.left() == full and t > 0.4, [s.left(), t])
