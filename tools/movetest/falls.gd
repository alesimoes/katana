extends SceneTree
# Rola de lado e cai do jeito certo? Aperta Alt com A e com D, parado e correndo, leva golpes de cada lado e cai de alturas; so texto. Dentro de um jogo montado:
#   godot --headless --fixed-fps 60 --path <jogo> --script <este arquivo>

var main: Node
var bad := 0


func wait(n: int) -> void:
	for i in n:
		await physics_frame


func key(k: Key, down: bool) -> void:
	var e := InputEventKey.new()
	e.physical_keycode = k
	e.keycode = k
	e.pressed = down
	Input.parse_input_event(e)


func check(what: String, seen: String, want: String, more := "") -> void:
	bad += int(seen != want)
	print("%s %s: %s %s" % ["ok  " if seen == want else "FAIL", what, seen, more])


func rest() -> void:
	for i in 400:
		await physics_frame
		if main.player.life.state == "free" and main.player.is_on_floor():
			break
	main.player.life.stamina = 100.0
	await wait(20)


func _initialize() -> void:
	main = load("res://main.tscn").instantiate()
	main.testing = true
	root.add_child(main)
	await wait(120)
	main.start(false)
	await wait(60)
	var p: Node = main.player
	var l: Node = p.life
	var home: Vector3 = p.global_position
	for n in root.find_children("*", "CharacterBody3D", true, false):      # os figurantes nascem em lugar sorteado: um deles no caminho encurtava a rolagem de um lado so
		if n != p:
			n.queue_free()
	var went_left := 0.0
	for run in [false, true]:
		for side in [[KEY_A, "roll_left", -1.0], [KEY_D, "roll_right", 1.0]]:
			p.global_position = home
			await rest()
			var right := Basis(Vector3.UP, p.pivot.rotation.y).x
			if run:
				key(KEY_SHIFT, true)
			key(side[0], true)
			await wait(25 if run else 2)
			var at: Vector3 = p.global_position
			key(KEY_ALT, true)
			await wait(3)
			key(KEY_ALT, false)
			key(side[0], false)
			key(KEY_SHIFT, false)
			var clip: String = l.act
			await wait(60)
			var went: float = (p.global_position - at).dot(right) * float(side[2])
			check("Alt + %s, %s" % ["A" if side[2] < 0.0 else "D", "running" if run else "standing"], clip, side[1], "%.2f m to that side" % went)
			if side[2] < 0.0:
				went_left = went
			else:
				check("both sides, %s" % ("running" if run else "standing"), "same" if absf(went - went_left) < 0.1 else "different", "same", "%.2f and %.2f m" % [went_left, went])
	for blow in [[Vector3(0, 0, 1), "knockdown", "knockdown", "from the front"], [Vector3(0, 0, -1), "knockdown", "fall_front", "from behind"], [Vector3(-1, 0, 0), "knockdown", "fall_left", "from the right"], [Vector3(1, 0, 0), "knockdown", "fall_right", "from the left"]]:
		p.global_position = home
		await rest()
		l.take(1.0, p.global_basis * blow[0], {"effect": blow[1], "push": 0.0}, null)
		var clip: String = l.act
		await wait(75)
		check("hit " + blow[3], clip, blow[2], "then " + l.act)
	for h in [[2.3, true, "stumble"], [3.4, true, "fall_roll"], [6.0, false, "fall_front"]]:
		p.global_position = home
		await rest()
		p.global_position = home + Vector3.UP * h[0]
		if h[1]:
			key(KEY_W, true)
		var clip := ""
		for i in 120:
			await physics_frame
			if l.state != "free":
				clip = l.act
				break
		key(KEY_W, false)
		check("a fall of %.1f m" % h[0], clip, h[2])
	print("falls: ", "ok" if bad == 0 else "%d failed" % bad)
	quit(int(bad > 0))
