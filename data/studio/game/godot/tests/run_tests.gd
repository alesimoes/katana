extends SceneTree
# Testes das regras: godot --headless --path . --script res://tests/run_tests.gd
# Com "-- trace=semente:passos" imprime o resumo do estado a cada 60 passos, para comparar com a versao de navegador.

const Loader := preload("res://scripts/game.gd")
const Core := preload("res://scripts/mech/core.gd")
const World := preload("res://scripts/mech/world.gd")
const Save := preload("res://scripts/mech/save.gd")
const Net := preload("res://scripts/mech/net.gd")

var failed := 0


func check(name: String, passed: bool) -> void:
	if not passed:
		failed += 1
		print("FAIL ", name)


func mash(seed_value: int, n: int) -> Array:
	var s := { "rng": seed_value }
	var out := []
	var m := 0
	for i in n:
		if i % 12 == 0:
			m = Core.random(s) & 255 & (Core.random(s) | 32)
		if Core.pick(s, 240) == 0:
			m |= 256
		out.append(m)
	return out


func play(game: Dictionary, w: Dictionary, keys: Array) -> Dictionary:
	for m in keys:
		World.step(w, [m, m >> 1], game)
	return w


func _init() -> void:
	var game := Loader.load_game()
	for a in OS.get_cmdline_user_args():
		if a.begins_with("trace="):
			trace(game, int(a.get_slice("=", 1).get_slice(":", 0)), int(a.get_slice(":", 1)))
			quit(0)
			return
	for i in game.levels.size():
		if game.proofs[i].is_empty():
			continue
		var one := { "def": game.def, "levels": [game.levels[i]] }
		var w := World.create(one, 1, 1, 1)
		for r in game.proofs[i]:
			for k in r[1]:
				if not w.won:
					World.step(w, [r[0]], one)
		check("level %d can be finished (the recorded proof wins)" % (i + 1), w.won)
	var keys := mash(5, 900)
	var a := play(game, World.create(game, 7, 1, 0), keys)
	check("the same seed and keys give the same game", Core.sum(a) == Core.sum(play(game, World.create(game, 7, 1, 0), keys)))
	check("the game is saved", Save.write("test", a, game.def))
	var r := Save.read("test", game.def)
	check("a saved game continues the same", r.has("state") and Core.sum(play(game, r.state, keys)) == Core.sum(play(game, a, keys)))
	check("a damaged save is refused", Save.unpack(Save.load_text("test").replace("tick", "tock"), game.def).get("error") == "damaged")
	if game.def.view != "grid":
		network(game)
	print("%d failed" % failed)
	quit(1 if failed else 0)


func network(game: Dictionary) -> void:
	var noise := { "rng": 11 }
	var s := [Net.create(game, 4, 2, 0, 2, 10), Net.create(game, 4, 2, 1, 2, 10)]
	var keys := [mash(21, 600), mash(22, 600)]
	var wire := []
	for t in 600:
		for m in wire.filter(func(x: Array) -> bool: return x[0] <= t):
			Net.receive(s[m[1]], Core.whole(JSON.parse_string(m[2])))
		wire = wire.filter(func(x: Array) -> bool: return x[0] > t)
		for i in 2:
			var r := Net.advance(s[i], keys[i][mini(s[i].frame, 599)])
			if Core.pick(noise, 100) >= 10:
				wire.append([t + 3 + Core.pick(noise, 4), 1 - i, JSON.stringify(r.send)])
	check("two players over a bad network see the same game", s[0].desync == -1 and s[1].desync == -1 and s[0].sum[0] >= 400 and s[0].back > 0)


func trace(game: Dictionary, seed_value: int, steps: int) -> void:
	var w := World.create(game, seed_value, 2, 0)
	var keys := mash(seed_value, steps)
	for i in steps:
		World.step(w, [keys[i], keys[i] >> 1], game)
		if i % 60 == 59:
			print("trace %d %d" % [i + 1, Core.sum(w)])
