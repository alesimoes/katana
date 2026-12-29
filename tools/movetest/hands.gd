extends SceneTree
# As teclas do jogador, uma por uma, como se alguem as apertasse (o jogador automatico nao passa por elas). Dentro de um jogo montado:
#   godot --headless --fixed-fps 60 --path <jogo> --script <este arquivo>

var main: Node
var saw: Array[String] = []
var ok := 0
var bad := 0


func check(what: String, good: bool, seen: Variant = "") -> void:
	ok += int(good)
	bad += int(not good)
	print("ok   " if good else "FAIL ", what, "" if good else "  seen: %s" % [seen])


func wait(n: int) -> void:
	for i in n:
		await physics_frame


func press(e: InputEvent, down: bool) -> void:
	e.pressed = down
	Input.parse_input_event(e)


func key(k: Key) -> InputEvent:
	var e := InputEventKey.new()
	e.physical_keycode = k
	e.keycode = k
	return e


func mouse(b: MouseButton) -> InputEvent:
	var e := InputEventMouseButton.new()
	e.button_index = b
	return e


func tap(e: InputEvent, frames := 4) -> void:
	press(e.duplicate(), true)
	await wait(frames)
	press(e.duplicate(), false)
	await wait(2)


func rest() -> void:      # espera o movimento acabar
	for i in 300:
		await physics_frame
		if main.player.life.state == "free" and main.player.life.then == "":
			break
	await wait(20)


func _initialize() -> void:
	main = preload("res://main.tscn").instantiate()
	main.testing = true
	root.add_child(main)
	await wait(5)
	main.start(false)
	await wait(30)
	main.lines.clear()
	main.choosing = false
	var p: Node3D = main.player
	var l: Node = p.life
	check("the player has life", l != null)
	if l == null:
		quit(1)
		return
	l.did.connect(func(what: String): saw.append(what))
	check("the game takes orders", main.can_act(), [main.state, main.lines, main.choosing])
	var from := p.global_position
	press(key(KEY_W), true)
	await wait(60)
	var walked := p.global_position.distance_to(from)
	press(key(KEY_SHIFT), true)
	from = p.global_position
	await wait(60)
	press(key(KEY_SHIFT), false)
	press(key(KEY_W), false)
	check("W walks", walked > 0.5, walked)
	check("Shift runs", p.global_position.distance_to(from) > walked, p.global_position.distance_to(from))
	await rest()
	var high := p.global_position.y
	press(key(KEY_SPACE), true)
	await wait(15)
	press(key(KEY_SPACE), false)
	check("Space jumps", p.global_position.y > high + 0.2, p.global_position.y - high)
	await wait(90)
	await tap(key(KEY_C))
	check("C crouches", l.crouched)
	await tap(key(KEY_C))
	check("C again stands", not l.crouched)
	await rest()
	saw.clear()
	await tap(key(KEY_ALT))
	check("Alt dodges", saw.has("dodge"), saw)
	await rest()
	for turn in 13:      # cada arma que ele carrega, e as maos
		var name: String = l.held.get("name", "hands")
		if l.ranged():
			saw.clear()
			press(mouse(MOUSE_BUTTON_RIGHT), true)
			for i in 300:
				await physics_frame
				if l.ready_to_shoot():
					break
			check(name + ": right button aims", l.state == "aim", l.state)
			await tap(mouse(MOUSE_BUTTON_LEFT))
			press(mouse(MOUSE_BUTTON_RIGHT), false)
			check(name + ": left button shoots", saw.has("shoot"), saw)
		else:
			saw.clear()
			await tap(mouse(MOUSE_BUTTON_LEFT))
			check(name + ": left button attacks", saw.has("attack"), saw)
			await rest()
			saw.clear()
			await tap(key(KEY_Q))
			check(name + ": Q is a heavy hit", saw.has("attack"), saw)
			await rest()
			press(mouse(MOUSE_BUTTON_RIGHT), true)
			await wait(12)
			check(name + ": right button blocks", l.state == "block", l.state)
			press(mouse(MOUSE_BUTTON_RIGHT), false)
		await rest()
		await tap(key(KEY_TAB))
		await rest()
		if l.held.get("name", "hands") == name:
			break
		check("Tab: %s to %s" % [name, l.held.get("name", "hands")], true)
	print("%d ok, %d failed" % [ok, bad])
	quit(1 if bad else 0)
