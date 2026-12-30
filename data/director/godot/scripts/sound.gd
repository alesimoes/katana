extends Node
# O som: musica calma e de luta, o ar do lugar, passos, golpes e avisos. Os arquivos vem de assets/sounds, feitos por build; o que faltar fica mudo.

const DIR := "res://assets/sounds/%s.wav"
const FAR := 18.0      # metros ate onde se ouve um passo

var main: Node
var kept := {}
var calm: AudioStreamPlayer
var war: AudioStreamPlayer
var heat := 0.0
var strides := {}      # quem -> metros desde o ultimo passo
var last := {}


func setup(game_node: Node) -> void:
	main = game_node
	calm = _loop("music_calm", -13.0)
	war = _loop("music_fight", -60.0)
	_loop("ambience", -8.0)
	main.told.connect(_told)


func _get_sound(what: String) -> AudioStream:
	if not kept.has(what):
		kept[what] = load(DIR % what) if ResourceLoader.exists(DIR % what) else null
	return kept[what]


func _loop(what: String, db: float) -> AudioStreamPlayer:
	var p := AudioStreamPlayer.new()
	p.stream = _get_sound(what)
	if p.stream is AudioStreamWAV:
		p.stream.loop_mode = AudioStreamWAV.LOOP_FORWARD
		p.stream.loop_end = int(p.stream.get_length() * p.stream.mix_rate)
	p.volume_db = db
	add_child(p)
	if p.stream:
		p.play()
	return p


func one(what: String, db := 0.0, at: Variant = null) -> void:
	var s := _get_sound(what)
	if s == null:
		return
	var p: Node = AudioStreamPlayer3D.new() if at is Vector3 else AudioStreamPlayer.new()
	p.stream = s
	p.volume_db = db
	p.pitch_scale = randf_range(0.94, 1.06) if at is Vector3 else 1.0
	add_child(p)
	if at is Vector3:
		p.unit_size = 5.0
		p.global_position = at
	p.finished.connect(p.queue_free)
	p.play()


func person(n: Node3D) -> void:      # chamado para cada pessoa que entra
	if n.life == null:
		return
	n.life.struck.connect(func(who: Node, _damage: float): one("hit_%d" % randi_range(1, 2), 0.0, who.global_position + Vector3.UP))
	n.life.did.connect(func(what: String):
		if what in ["attack", "shoot"]:
			one("swing", -7.0, n.global_position + Vector3.UP)
		elif what == "guard":
			one("clang", -3.0, n.global_position + Vector3.UP)
		elif what == "equip":
			one("draw", -5.0, n.global_position + Vector3.UP))


func _told(what: String, _value: String) -> void:
	var s: String = {"mission_started": "begin", "mission_done": "done", "mission_failed": "failed", "taken": "take", "line": "line"}.get(what, "")
	if s != "":
		one(s, -8.0 if s != "line" else -20.0)


func _process(delta: float) -> void:
	if main == null or main.player == null:
		return
	var fight := false
	for f in main.foes:
		fight = fight or (not f.down and f.global_position.distance_to(main.player.global_position) < 16.0)
	heat = move_toward(heat, 1.0 if fight else 0.0, delta * 0.5)
	calm.volume_db = lerpf(-13.0, -45.0, heat)
	war.volume_db = lerpf(-50.0, -9.0, sqrt(heat))
	if main.state != "play":
		return
	for n in [main.player] + get_tree().get_nodes_in_group("walkers"):
		var p: Vector3 = n.global_position
		var was: Vector3 = last.get(n.get_instance_id(), p)
		last[n.get_instance_id()] = p
		if not n.is_on_floor() or n.get("car") or p.distance_to(main.player.global_position) > FAR:
			continue
		var gone := Vector2(p.x - was.x, p.z - was.z).length()
		var run := gone / maxf(delta, 0.001) > 3.0
		var far: float = strides.get(n.get_instance_id(), 0.0) + (gone if gone < 1.0 else 0.0)
		if far > (1.25 if run else 0.72):
			far = 0.0
			one("step_%d" % randi_range(1, 3), -9.0 if run else -14.0, p)
		strides[n.get_instance_id()] = far
