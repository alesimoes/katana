extends SceneTree
# Joga a historia inteira sem tela: godot --headless --path . --script res://tests/run_tests.gd
# Uma partida por jeito de escolher (a primeira opcao em toda decisao, depois a segunda...). O tempo corre RATE vezes mais depressa, com o
# mesmo passo de fisica de um jogo normal. Falha quando um objetivo nao se cumpre ou quando uma missao nao foi jogada em partida nenhuma.

const RATE := 12
const Bot := preload("res://scripts/bot.gd")
const MainScene := preload("res://main.tscn")

var main: Node
var bot: Node
var games := 1
var turn := 0
var played := {}
var clock := 0.0
var fails := 0
var bad := 0
var where := ""


func _initialize() -> void:
	Engine.physics_ticks_per_second = 60 * RATE
	Engine.time_scale = RATE
	Engine.max_physics_steps_per_frame = 60
	seed(7)
	var game: Dictionary = preload("res://scripts/story.gd").read_game()
	for m in game.get("missions", []):
		for s in m.steps:
			if s["do"] == "choose":
				games = maxi(games, s.options.size())
	_begin()


func _begin() -> void:
	main = MainScene.instantiate()
	main.testing = true
	bot = Bot.new()
	bot.main = main
	bot.choice = turn
	main.add_child(bot)
	main.told.connect(_told)
	root.add_child(main)
	clock = 0.0
	fails = 0
	print("game %d of %d" % [turn + 1, games])


func _told(what: String, value: String) -> void:
	bot.spent = 0.0
	bot.goal = Vector3.INF
	if what == "mission_started":
		where = value
	elif what == "step":
		where = "%s, step %s" % [main.story.mission, value]
	elif what == "mission_done":
		fails = 0
		played[value] = true
		print("mission %s: done, %.0f s, %.0f m on foot so far" % [value, clock, bot.walked])
	elif what == "mission_failed":
		fails += 1
		print("mission failed: %s (try %d)" % [value, fails])
	elif what == "choice":
		print("choice: %s" % value)


func _physics_process(delta: float) -> bool:
	if main == null or bot == null:      # um script com erro: ja foi dito acima
		quit(1)
		return true
	clock += delta
	if main.game.is_empty():
		bad += 1
	elif fails >= 6:
		_wrong("it was failed %d times by the automatic player; make it easier (fewer or weaker enemies, more seconds)" % fails)
	elif bot.spent > _patience():
		var p: Vector3 = main.player.global_position
		_wrong("the automatic player did not finish it in %d seconds; it stopped at [%.1f, %.1f, %.1f] in %s, going to %s" % [int(bot.spent), p.x, p.y, p.z, main.place, str(main.target().get("pos", "nowhere"))])
	elif not main.ended:
		return false
	main.queue_free()
	root.remove_child(main)
	turn += 1
	if bad == 0 and turn < games:
		_begin()
		return false
	if bad == 0:
		var story: Array = preload("res://scripts/story.gd").read_game().missions
		for m in story:
			if not played.has(m.id):
				_wrong("mission %s was not reached in any of the %d games" % [m.id, games])
		print("story: %d of %d missions played" % [played.size(), story.size()])
	main = null
	quit(1 if bad > 0 else 0)
	return true


func _patience() -> float:
	var s: Dictionary = main.story.current_step()
	return 120.0 + float(s.get("seconds", 0)) + 40.0 * float(s.get("count", 0)) + (main.player.global_position.distance_to(bot.goal) if bot.goal != Vector3.INF else 0.0)


func _wrong(text: String) -> void:
	bad += 1
	printerr("ERROR: %s: %s" % [where, text])
