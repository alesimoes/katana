extends Node3D
# O jogo: lugares, elenco, veiculos, missoes e a passagem do tempo. As regras da historia estao em story.gd; o que e so deste jogo, em extra.gd.

signal told(what: String, value: String)      # mission_started, mission_done, mission_failed, step, ended: os testes acompanham por aqui

const Words := preload("res://scripts/words.gd")
const Story := preload("res://scripts/story.gd")
const Ground := preload("res://scripts/ground.gd")
const Player := preload("res://scripts/player.gd")
const Npc := preload("res://scripts/npc.gd")
const Sway := preload("res://scripts/sway.gd")
const Far := preload("res://scripts/far.gd")      # as copias leves, de longe
const Car := preload("res://scripts/car.gd")
const Horse := preload("res://scripts/horse.gd")
const Hud := preload("res://scripts/hud.gd")
const Extra := preload("res://scripts/extra.gd")
const Sound := preload("res://scripts/sound.gd")

var game := {}
var story := Story.new()
var extra := Extra.new()
var hud: Hud
var sound: Sound      # nada, sem tela
var player: Player
var ground: Ground
var place := ""
var world: Node3D      # o que existe so no lugar atual
var people := {}
var cars := {}
var car_at := {}      # id -> {place, xform}
var foes: Array[Node] = []
var loot: Array[Dictionary] = []      # {node, item, step}
var taken := {}
var doors: Array[Dictionary] = []      # {pos, to, leave}
var leaves: Array[Dictionary] = []      # folhas de porta do modelo
var lines: Array = []
var after_lines := Callable()
var choosing := false
var state := "menu"
var turn := 0          # reveza os corpos de um grupo (looks)
var left := 0          # quantos faltam no objetivo atual
var timer := -1.0
var held := 0.0
var fought := {}
var testing := false
var show_models := true
var prompt := {}
var sun := DirectionalLight3D.new()
var sky := ProceduralSkyMaterial.new()
var air := Environment.new()
var rain: GPUParticles3D
var ended := false
var pace := 0.016      # segundos por quadro, na media
var calm := 0.0        # desde a ultima mudanca de qualidade
var thrift := 0        # quantos efeitos ja sairam
var began := {}         # onde e em que lugar o objetivo atual comecou


func _ready() -> void:
	game = Story.read_game()
	if game.is_empty():
		push_error("data/game.json is missing or damaged: build the project again")
		return
	Words.lang = game.language
	show_models = DisplayServer.get_name() != "headless" or "--models" in OS.get_cmdline_user_args()      # o teste de cavalgar mede os ossos sem tela
	story.setup(game)
	_keys()
	for m in game.missions:
		for s in m.steps:
			if s["do"] in ["defeat", "escape", "survive"] and s.has("who"):
				fought[s.who] = true
	hud = Hud.new()
	add_child(hud)
	hud.small.main = self
	hud.large.main = self
	hud.picked.connect(pick)
	hud.menu.connect(_menu)
	_credits()
	_sky()
	for id in game.vehicles:
		var v: Dictionary = game.vehicles[id]
		if v.has("place"):
			car_at[id] = {"place": v.place, "xform": _car_start(v)}
	player = Player.new()
	player.build(game.player, game.characters[game.player], show_models)
	add_child(player)
	player.setup(self)
	if show_models:
		sound = Sound.new()
		add_child(sound)
		sound.setup(self)
		sound.person(player)
	open_place(game.place)
	if testing:
		start(false)
	else:
		var saved := FileAccess.file_exists(_save_path())
		hud.open_menu(game.title, game.get("about", ""), ["continue", "new", "quit"] if saved else ["new", "quit"])


func _credits() -> void:      # mapas e fotos livres pedem que o credito apareca: no menu e no canto da tela
	var text := FileAccess.get_file_as_string("res://data/credits.txt") if FileAccess.file_exists("res://data/credits.txt") else ""
	hud.credits = text
	if "OpenStreetMap" in text:
		hud.source.text = "\u00a9 OpenStreetMap contributors"


func _keys() -> void:
	var keys := {"left": [KEY_A, KEY_LEFT], "right": [KEY_D, KEY_RIGHT], "forward": [KEY_W, KEY_UP], "back": [KEY_S, KEY_DOWN], "run": [KEY_SHIFT], "jump": [KEY_SPACE], "use": [KEY_E], "pause": [KEY_ESCAPE], "map": [KEY_M], "attack": [], "look_left": [], "look_right": [], "look_up": [], "look_down": []}
	var pads := {"jump": JOY_BUTTON_A, "use": JOY_BUTTON_X, "attack": JOY_BUTTON_RIGHT_SHOULDER, "run": JOY_BUTTON_LEFT_SHOULDER, "pause": JOY_BUTTON_START, "map": JOY_BUTTON_BACK}
	var axes := {"left": [JOY_AXIS_LEFT_X, -1], "right": [JOY_AXIS_LEFT_X, 1], "forward": [JOY_AXIS_LEFT_Y, -1], "back": [JOY_AXIS_LEFT_Y, 1], "look_left": [JOY_AXIS_RIGHT_X, -1], "look_right": [JOY_AXIS_RIGHT_X, 1], "look_up": [JOY_AXIS_RIGHT_Y, -1], "look_down": [JOY_AXIS_RIGHT_Y, 1]}
	for a in keys:
		if InputMap.has_action(a):
			continue
		InputMap.add_action(a, 0.2)
		for k in keys[a]:
			var e := InputEventKey.new()
			e.physical_keycode = k
			InputMap.action_add_event(a, e)
		if pads.has(a):
			var b := InputEventJoypadButton.new()
			b.button_index = pads[a]
			InputMap.action_add_event(a, b)
		if axes.has(a):
			var m := InputEventJoypadMotion.new()
			m.axis = axes[a][0]
			m.axis_value = axes[a][1]
			InputMap.action_add_event(a, m)
	var click := InputEventMouseButton.new()
	click.button_index = MOUSE_BUTTON_LEFT
	InputMap.action_add_event("attack", click)


static func v3(a: Array) -> Vector3:
	return Vector3(a[0], a[1], a[2])


func _car_start(v: Dictionary) -> Transform3D:
	return Transform3D(Basis(Vector3.UP, deg_to_rad(float(v.yaw))), v3(v.pos) + Vector3.UP * 0.45)


# ---- ceu, hora e tempo ----
func _sky() -> void:
	var dome := Sky.new()
	dome.sky_material = sky
	if show_models:
		var puff := FastNoiseLite.new()
		puff.frequency = 0.004
		puff.fractal_octaves = 6
		puff.seed = 4
		var ramp := Gradient.new()
		ramp.offsets = PackedFloat32Array([0.52, 0.72, 1.0])
		ramp.colors = PackedColorArray([Color(0, 0, 0), Color(0.6, 0.6, 0.6), Color(1, 1, 1)])
		var cover := NoiseTexture2D.new()
		cover.width = 2048
		cover.height = 1024
		cover.seamless = true
		cover.noise = puff
		cover.color_ramp = ramp
		sky.sky_cover = cover
	air.background_mode = Environment.BG_SKY
	air.sky = dome
	air.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	air.tonemap_mode = Environment.TONE_MAPPER_AGX
	air.ssao_enabled = true
	air.ssil_enabled = true
	air.glow_enabled = true
	air.fog_enabled = true
	air.fog_sky_affect = 0.0
	air.fog_aerial_perspective = 0.6
	air.ambient_light_sky_contribution = 0.55
	var node := WorldEnvironment.new()
	node.environment = air
	add_child(node)
	sun.shadow_enabled = true
	sun.directional_shadow_max_distance = 220
	sun.light_angular_distance = 0.5
	add_child(sun)


func set_time(hour: float, weather: String) -> void:
	var up := sin((hour - 6.0) / 12.0 * PI)      # 0 no nascer e no por do sol, 1 ao meio-dia, negativo a noite
	var night := up < 0.0
	var dull := weather != "clear"
	Sway.blow = Sway.R.get("wind", {}).get(weather, 0.8)
	sun.rotation = Vector3(-maxf(absf(up), 0.12) * 1.25, deg_to_rad(-60 + (hour - 12.0) * 12.0), 0)
	var warm := clampf(1.0 - up * 2.2, 0, 1)
	sun.light_color = Color(0.62, 0.72, 1.0) if night else Color(1, 0.97, 0.92).lerp(Color(1, 0.62, 0.36), warm)
	sun.light_energy = (0.16 if night else lerpf(0.65, 1.4, clampf(up, 0, 1))) * (0.35 if dull else 1.0)
	var top := Color(0.015, 0.025, 0.07) if night else Color(0.16, 0.34, 0.66).lerp(Color(0.2, 0.22, 0.42), warm)
	var low := Color(0.05, 0.06, 0.11) if night else Color(0.66, 0.76, 0.88).lerp(Color(0.95, 0.56, 0.34), warm)
	if dull:
		var gray := (top.get_luminance() + low.get_luminance()) * 0.55
		top = top.lerp(Color(gray, gray, gray * 1.05), 0.8)
		low = low.lerp(Color(gray, gray, gray * 1.05), 0.8)
	sky.sky_top_color = top
	sky.sky_horizon_color = low
	sky.sky_cover_modulate = Color(0.1, 0.11, 0.15) if night else low.lerp(Color(1, 1, 1), 0.4) * (0.25 if dull else 0.6)
	sky.ground_horizon_color = low
	sky.ground_bottom_color = top.darkened(0.4)
	air.ambient_light_energy = 0.7 if not night else 1.6
	air.fog_light_color = low
	air.fog_sky_affect = 1.0 if weather == "fog" else 0.0
	air.ambient_light_color = low.lerp(Color(0.8, 0.76, 0.7), 0.5) if not night else Color(0.2, 0.22, 0.3)
	air.fog_density = {"fog": 0.022, "rain": 0.006, "cloudy": 0.0015}.get(weather, 0.0006)
	if weather == "rain" and rain == null and show_models:
		_make_rain()
	if rain:
		rain.emitting = weather == "rain"
	for c in cars.values():
		c.lights(night or warm > 0.9)
	set_meta("night", night or warm > 0.9)


func _make_rain() -> void:
	rain = GPUParticles3D.new()
	rain.amount = 5000
	rain.lifetime = 0.9
	rain.local_coords = false
	rain.visibility_aabb = AABB(Vector3(-30, -30, -30), Vector3(60, 60, 60))
	var p := ParticleProcessMaterial.new()
	p.emission_shape = ParticleProcessMaterial.EMISSION_SHAPE_BOX
	p.emission_box_extents = Vector3(22, 1, 22)
	p.direction = Vector3(0.05, -1, 0)
	p.spread = 1
	p.initial_velocity_min = 16
	p.initial_velocity_max = 20
	rain.process_material = p
	var drop := QuadMesh.new()
	drop.size = Vector2(0.012, 0.5)
	var m := StandardMaterial3D.new()
	m.albedo_color = Color(0.75, 0.82, 0.9, 0.32)
	m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	m.billboard_mode = BaseMaterial3D.BILLBOARD_FIXED_Y
	drop.material = m
	rain.draw_pass_1 = drop
	add_child(rain)


func _hour() -> void:      # a da missao vale mais que a do capitulo dela
	var m := story.current()
	var chapter := {}
	for c in game.chapters:
		if c.id == (m.chapter if not m.is_empty() else get_meta("chapter", "")):
			chapter = c
	set_time(float(m.get("hour", chapter.get("hour", 15))), m.get("weather", chapter.get("weather", "clear")))


# ---- lugares ----
func open_place(id: String, at: Variant = null) -> void:
	if player.car:
		leave_car()
	_keep_cars()
	if world:
		world.queue_free()
		remove_child(world)
	place = id
	people.clear()
	cars.clear()
	foes.clear()
	loot.clear()
	doors.clear()
	leaves.clear()
	world = Node3D.new()
	world.name = "World"
	add_child(world)
	ground = Ground.new()
	if not ground.open("res://data/%s.ground" % id):
		push_error("data/%s.ground is missing or damaged: build the project again" % id)
		return
	world.add_child(ground.body)
	ground.parked = cars
	var info: Dictionary = game.places[id]
	if show_models:
		_scenery(id, info)
	for p in game.places:
		var other: Dictionary = game.places[p]
		if other.get("in", "") == id:
			doors.append({"pos": v3(other.at), "to": p, "leave": false})
	if info.has("in"):
		doors.append({"pos": v3(info.spawn), "to": info["in"], "leave": true})
	for c in game.characters:
		var ch: Dictionary = game.characters[c]
		if c == game.player or story.beaten.has(c) or ch.get("place", "") != id or (ch.role == "enemy" and fought.has(c) and not _wanted(c)):
			continue
		var many := int(ch.get("count", 1)) if ch.role in ["civil", "enemy"] else 1
		for i in many:
			var where := v3(ch.pos) if i == 0 else ground.snap(v3(ch.pos) + Vector3(randf_range(-14, 14), 0, randf_range(-14, 14)))
			var n := add_person(c, where, {"civil": "stroll", "enemy": "hunt"}.get(ch.role, "stand"))
			if i == 0:
				people[c] = n
			if ch.role == "enemy":
				foes.append(n)
	for c in car_at:
		if car_at[c].place == id:
			_add_car(c)
	for i in game.items:
		var it: Dictionary = game.items[i]
		if it.get("place", "") == id and not taken.has(i):
			_add_loot(i, v3(it.pos), false)
	player.global_position = (at if at is Vector3 else ground.spawn) + Vector3.UP * 0.05
	player.velocity = Vector3.ZERO
	if not story.mission.is_empty():
		_step_things()
	_hour()
	extra.place_opened(self, id)


func _wanted(c: String) -> bool:      # inimigo com quem tambem se fala fica no lugar dele
	for m in game.missions:
		if m.get("giver", "") == c:
			return true
		for s in m.steps:
			if s["do"] in ["talk", "deliver"] and s.get("who", "") == c:
				return true
	return false


func _scenery(id: String, info: Dictionary) -> void:
	var path := "res://assets/%s.glb" % id
	if info.model and ResourceLoader.exists(path):
		var scene: Node3D = load(path).instantiate()
		world.add_child(scene)
		for l: Light3D in scene.find_children("*", "Light3D", true, false):      # o modelo diz candelas; aqui o sol vale 2
			l.light_energy = minf(l.light_energy * 0.012, 2.5)
			l.distance_fade_enabled = true
			l.distance_fade_begin = 45.0
			l.distance_fade_length = 15.0
		for n in scene.find_children("door_*", "Node3D", true, false):
			var x: Variant = n.get_meta("extras") if n.has_meta("extras") else null
			if x is Dictionary and x.has("open"):
				leaves.append({"node": n, "open": float(x["open"]), "shut": n.rotation.y})
		_plain(9000.0, ground.low - 0.4, Color(0.2, 0.22, 0.16))      # o horizonte, para a cidade nao acabar no vazio
		return
	_plain(240.0, 0.0, Color(0.38, 0.4, 0.42))


func _plain(side: float, y: float, color: Color) -> void:
	var plane := PlaneMesh.new()
	plane.size = Vector2(side, side)
	var m := StandardMaterial3D.new()
	m.albedo_color = color
	m.roughness = 1
	plane.material = m
	var node := MeshInstance3D.new()
	node.mesh = plane
	node.position.y = y
	world.add_child(node)


func add_person(id: String, at: Vector3, mode: String) -> Npc:
	var n := Npc.new()
	var looks: Array = game.characters[id].get("looks", [id])
	turn += 1
	var look: String = looks[turn % looks.size()]
	n.build(id, game.characters[id], show_models, look, game.characters[look])
	n.position = at + Vector3.UP * 0.05      # antes de entrar: senao empurra quem estiver na origem
	world.add_child(n)
	n.rotation.y = deg_to_rad(float(game.characters[id].get("yaw", 0)))
	n.setup(self, mode)
	n.add_to_group("walkers")
	if sound:
		sound.person(n)
	return n


func _add_car(id: String) -> void:
	var c: Node3D = Horse.new() if game.vehicles[id].has("horse") else Car.new()
	c.build(id, game.vehicles[id], show_models)
	world.add_child(c)
	c.global_transform = car_at[id].xform
	cars[id] = c
	c.lights(get_meta("night", false))


func _keep_cars() -> void:
	for id in cars:
		car_at[id] = {"place": place, "xform": cars[id].global_transform}


func car_home(c: Node3D) -> void:
	c.global_transform = _car_start(game.vehicles[c.id])
	c.linear_velocity = Vector3.ZERO
	c.angular_velocity = Vector3.ZERO


func _add_loot(item: String, at: Vector3, from_step: bool) -> void:
	var node := Node3D.new()
	world.add_child(node)
	node.global_position = at
	if show_models:
		var path := "res://assets/%s.glb" % item
		if game.items[item].model and ResourceLoader.exists(path):
			var thing: Node3D = load(path).instantiate()
			node.add_child(thing)
			Far.attach(thing)
		var blade: String = player.life.facts.get("carry", {}).get(item, "") if player.life else ""      # arma sem modelo proprio: a mesma que vai para a mao
		var hilt := "res://assets/weapons/%s.glb" % blade
		var drawn: bool = game.items[item].model or (blade != "" and ResourceLoader.exists(hilt))
		if drawn and not game.items[item].model:
			var w: Node3D = load(hilt).instantiate()
			w.position.y = 0.78
			w.rotation = Vector3(deg_to_rad(172), 0.6, 0)
			node.add_child(w)
		var glow := OmniLight3D.new()
		glow.light_color = Color(1, 0.8, 0.45)
		glow.omni_range = 2.5
		glow.light_energy = 1.2
		glow.position.y = 0.7
		node.add_child(glow)
		if not drawn:
			var ball := SphereMesh.new()
			ball.radius = 0.12
			ball.height = 0.24
			var m := StandardMaterial3D.new()
			m.albedo_color = Color(1, 0.85, 0.5)
			m.emission_enabled = true
			m.emission = Color(1, 0.75, 0.35)
			m.emission_energy_multiplier = 2.5
			ball.material = m
			var dot := MeshInstance3D.new()
			dot.mesh = ball
			dot.position.y = 0.7
			node.add_child(dot)
	loot.append({"node": node, "item": item, "step": from_step})


func door_to(target: String) -> Dictionary:      # a proxima porta no caminho ate o lugar `target`
	var hop := target
	while hop != "" and hop != place:
		var up: String = game.places[hop].get("in", "")
		if up == place:
			for d in doors:
				if d.to == hop and not d.leave:
					return d
		hop = up
	for d in doors:
		if d.leave:
			return d
	return {}


# ---- missoes ----
func start(resume: bool) -> void:
	state = "play"
	Input.mouse_mode = Input.MOUSE_MODE_CAPTURED if show_models else Input.MOUSE_MODE_VISIBLE
	if resume:
		var f := FileAccess.open(_save_path(), FileAccess.READ)
		var d: Variant = JSON.parse_string(f.get_as_text()) if f else null
		if d is Dictionary:
			story.from_data(d.get("story", {}))
			taken = d.get("taken", {})
			set_meta("chapter", d.get("chapter", ""))
			var had := story.mission      # a missao em curso volta no objetivo em que estava; a que corre contra o tempo, do comeco
			var at: Array = d.get("at", [])
			var where: String = d.get("place", game.place) if game.places.has(d.get("place", "")) else game.place
			story.mission = ""
			open_place(where, v3(at) if at.size() == 3 and where == d.get("place", "") else null)
			if had != "":
				var m: Dictionary = story.by_id[had]
				var goal := int(d.get("step", 0))
				if goal > 0 and goal < m.steps.size() and float(m.get("seconds", 0)) == 0.0:
					story.mission = had
					story.step = goal
					_step_begin()
				else:
					_mission_begin(had)
	_hour()
	extra.started(self)


func can_act() -> bool:
	return state == "play" and lines.is_empty() and not choosing


func _mission_begin(id: String) -> void:
	story.begin(id)
	var m := story.current()
	player.health = player.full
	told.emit("mission_started", id)
	if get_meta("chapter", "") != m.chapter:
		set_meta("chapter", m.chapter)
		for c in game.chapters:
			if c.id == m.chapter and not testing:
				hud.show_card(c.title, "%s\n%s" % [c.get("when", ""), c.get("text", "")])
	if not testing:
		hud.show_note(m.title)
	_hour()
	timer = float(m.get("seconds", -1))
	extra.mission_started(self, id)
	say(m.get("say", []), _step_begin)


func _step_begin() -> void:
	var s := story.current_step()
	if s.is_empty():
		return
	left = int(s.get("count", 1))
	began = {"place": place, "at": player.global_position}
	if s.has("seconds"):
		timer = float(s.seconds)
	elif story.current().get("seconds", 0) == 0:
		timer = -1.0
	held = 0.0
	told.emit("step", "%d %s" % [story.step + 1, s["do"]])
	set_meta("spots", s.get("spots", []).duplicate())
	_step_things()
	_save()
	if s["do"] == "choose":
		choosing = true
		hud.show_options(s.ask, s.options)
	elif s["do"] in ["defeat", "escape", "survive"]:
		say(s.get("say", []), func(): pass)


func _step_things() -> void:      # o que o objetivo poe no lugar atual
	var s := story.current_step()
	if s.is_empty() or (s.has("place") and s.place != place):
		return
	var spots: Array = get_meta("spots", [])
	match s["do"]:
		"get":
			for p in spots:
				_add_loot(s.item, v3(p), true)
		"defeat":
			_drop_person(s.who)
			for p in spots:
				_foe(s.who, v3(p))
		"escape":
			_drop_person(s.who)
			_foe(s.who, v3(s.pos))
		"survive":
			if s.has("who"):
				for i in int(s.get("count", 3)):
					var a := TAU * i / float(s.get("count", 3))
					_foe(s.who, ground.snap(player.global_position + Vector3(cos(a), 0, sin(a)) * 14.0))


func _drop_person(id: String) -> void:
	if people.has(id):
		foes.erase(people[id])
		people[id].queue_free()
		people.erase(id)


func _foe(id: String, at: Vector3) -> void:
	var n := add_person(id, at, "hunt")
	n.set_meta("step", true)
	foes.append(n)
	if story.current_step().get("do", "") == "escape":
		n.speed = 3.4
		n.health = 1e9


func foe_down(n: Node) -> void:
	foes.erase(n)
	if people.get(n.id) == n:
		people.erase(n.id)
	var s := story.current_step()
	if n.has_meta("step") and s.get("do", "") == "defeat" and s.who == n.id:
		var spots: Array = get_meta("spots", [])
		if not spots.is_empty():
			spots.pop_back()
		left -= 1
		if left <= 0:
			if int(game.characters[n.id].get("count", 1)) == 1 and int(s.get("count", 1)) == 1:
				story.beaten[n.id] = true
			_step_done()


func _clear_step() -> void:
	for n in foes.duplicate():
		if n.has_meta("step"):
			foes.erase(n)
			n.queue_free()
	for l in loot.duplicate():
		if l.step:
			loot.erase(l)
			l.node.queue_free()


func _step_done() -> void:
	var s := story.current_step()
	_clear_step()
	timer = -1.0 if s.has("seconds") else timer
	var m := story.current()
	if story.advance():
		timer = -1.0
		if not testing:
			hud.show_note(Words.say("done", m.title) + ("\n" + Words.say("gained", ", ".join(m.gives.map(func(i): return game.items[i].name))) if m.gives.size() > 0 else ""))
		_save()
		told.emit("mission_done", m.id)
		extra.mission_done(self, m.id)
	else:
		_step_begin()


func fail(why: String) -> void:
	if state != "play":
		return
	var had := story.mission
	told.emit("mission_failed", "%s: %s" % [had, why])
	hud.show_note(Words.say("failed", Words.say(why)))
	if player.car:
		leave_car()
	_restart(had, story.step)


func _restart(id: String, step := 0) -> void:      # no comeco do objetivo em que caiu; pedido no menu, ou contra o tempo, do comeco da missao
	_clear_step()
	lines.clear()
	choosing = false
	hud.close_talk()
	player.health = player.full
	if player.life:
		player.life.stand()
	var m: Dictionary = story.by_id.get(id, {})
	var from := step if step > 0 and step < m.get("steps", []).size() and not m.has("seconds") and not began.is_empty() else 0
	for s in m.get("steps", []).slice(from):      # o que foi pego nesta tentativa volta para o mundo
		if s["do"] == "get":
			story.items.erase(s.item)
		if s["do"] == "drive" and cars.has(s.vehicle):
			car_home(cars[s.vehicle])
	story.mission = ""
	story.step = 0
	timer = -1.0
	if from > 0:
		open_place(began.place, began.at)
		story.mission = id
		story.step = from
		_step_begin()
		return
	var home: String = game.characters[m.giver].get("place", place) if m.has("giver") else m.get("place", place)
	open_place(home, v3(game.characters[m.giver].pos) + Vector3(0.8, 0, 0.8) if m.has("giver") else null)
	if id != "":
		_mission_begin(id)


func say(list: Array, then: Callable) -> void:
	lines = list.duplicate()
	after_lines = then
	if lines.is_empty():
		then.call()
	else:
		_line()


func _line() -> void:
	var l: Dictionary = lines[0]
	told.emit("line", l.who)
	var speaker := ""
	if l.who == "player":
		speaker = game.characters[game.player].name
	elif game.characters.has(l.who):
		speaker = game.characters[l.who].name
	hud.show_line(speaker, l.text)


func next_line() -> void:
	lines.pop_front()
	if lines.is_empty():
		hud.close_talk()
		after_lines.call()
	else:
		_line()


func pick(i: int) -> void:
	if not choosing:
		return
	var s := story.current_step()
	if i >= s.options.size():
		return
	choosing = false
	hud.close_talk()
	story.flags[Story.slug(s.options[i].flag)] = true
	told.emit("choice", s.options[i].text)
	say(s.options[i].get("say", []), _step_done)


# ---- o que o E faz agora ----
func _near(p: Vector3, r: float) -> bool:
	var d := p - player.global_position
	return Vector2(d.x, d.z).length() < r and absf(d.y) < 2.2


func _find_prompt() -> Dictionary:
	if player.car is Horse:
		return {"do": "out", "text": Words.say("e_dismount")} if player.car.ridden() and absf(player.car.speed) < 2.0 else {}
	if player.car:
		return {"do": "out", "text": Words.say("e_out")} if player.car.linear_velocity.length() < 4.0 else {}
	var s := story.current_step()
	if not s.is_empty() and s["do"] in ["talk", "deliver"] and people.has(s.who) and _near(people[s.who].global_position, Player.RULES.mission.talk):
		return {"do": "talk", "text": Words.say("e_talk", game.characters[s.who].name)}
	for l in loot:
		if _near(l.node.global_position, Player.RULES.mission.take):
			return {"do": "take", "loot": l, "text": Words.say("e_take", game.items[l.item].name)}
	if story.mission == "":
		for m in story.open_missions():
			if m.has("giver") and people.has(m.giver) and _near(people[m.giver].global_position, Player.RULES.mission.talk):
				return {"do": "mission", "id": m.id, "text": Words.say("e_mission", m.title)}
	for c in cars.values():
		if _near(c.global_position, Player.RULES.mission.car):
			return {"do": "car", "car": c, "text": Words.say("e_mount" if c is Horse else "e_car", c.info.name)}
	for d in doors:
		if _near(d.pos, Player.RULES.mission.door):
			return {"do": "door", "door": d, "text": Words.say("e_leave" if d.leave else "e_enter", game.places[d.to].name)}
	return {}


func use() -> void:
	if state != "play" or choosing:
		return
	if not lines.is_empty():
		next_line()
		return
	match prompt.get("do", ""):
		"talk":
			var s := story.current_step()
			if s["do"] == "deliver":
				story.items.erase(s.item)
			say(s.get("say", []), _step_done)
		"mission":
			_mission_begin(prompt.id)
		"take":
			_take(prompt.loot)
		"car":
			enter_car(prompt.car)
		"out":
			get_out()
		"door":
			var d: Dictionary = prompt.door
			var from := place
			open_place(d.to, v3(game.places[from].at) if d.leave else null)
	prompt = {}


func _take(l: Dictionary) -> void:
	loot.erase(l)
	told.emit("taken", l.item)
	var at: Vector3 = l.node.global_position
	l.node.queue_free()
	var it: Dictionary = game.items[l.item]
	if it.kind == "heal":
		player.health = minf(player.full, player.health + float(it.get("amount", 50)))
	else:
		story.items[l.item] = int(story.items.get(l.item, 0)) + 1
	if not l.step:
		taken[l.item] = true
		return
	var spots: Array = get_meta("spots", [])
	for p in spots:
		if v3(p).distance_to(at) < 0.1:
			spots.erase(p)
			break
	left -= 1
	if left <= 0:
		say(story.current_step().get("say", []), _step_done)


func get_out() -> void:      # do cavalo desce-se com calma
	if player.car is Horse:
		player.car.dismount()
	else:
		leave_car()


func let_down() -> void:      # acabou de desmontar: fica onde a animacao o deixou
	var c: Node3D = player.car
	var at: Vector3 = c.spot()
	leave_car()
	if not player.test_move(Transform3D(Basis.IDENTITY, at + Vector3.UP * 0.1), Vector3.ZERO):
		player.global_position = at
	player.rotation.y = c.rotation.y - PI / 2


func enter_car(c: Node3D) -> void:
	if c is Horse:
		player.arm.add_excluded_object(c.get_rid())
		player.look(c.global_rotation.y)
		c.mount(player)
		return
	c.upright()
	player.car = c
	c.rider = player
	player.visible = false
	player.collision_layer = 0
	player.collision_mask = 0
	player.arm.add_excluded_object(c.get_rid())
	player.look(c.global_rotation.y)


func leave_car() -> void:
	var c: Node3D = player.car
	if c is Horse:
		c.let_go()
	player.car = null
	c.rider = null
	player.arm.remove_excluded_object(c.get_rid())
	player.collision_layer = 1
	player.collision_mask = 1
	player.visible = true
	player.velocity = Vector3.ZERO
	var side := float(c.info.high[0]) + 0.6
	var out: Vector3 = c.global_position - c.global_basis.x * side
	for k in [-1.0, 1.0]:      # o lado que estiver livre
		var p: Vector3 = c.global_position + c.global_basis.x * side * k + Vector3.UP * 0.4
		if not player.test_move(Transform3D(Basis.IDENTITY, p), Vector3.ZERO):
			out = p
			break
	player.global_position = out


# ---- cada quadro ----
func target() -> Dictionary:      # para onde ir agora: {pos, what}; vazio = nada a fazer
	var s := story.current_step()
	if s.is_empty():
		for m in story.open_missions():
			var where: String = game.characters[m.giver].get("place", place) if m.has("giver") else m.get("place", place)
			if where != place:
				var d := door_to(where)
				return {"pos": d.pos, "what": "door"} if not d.is_empty() else {}
			if m.has("giver") and people.has(m.giver):
				return {"pos": people[m.giver].global_position, "what": "person"}
			if m.has("pos"):
				return {"pos": v3(m.pos), "what": "spot"}
		return {}
	if s["do"] == "drive" and (player.car == null or player.car.id != s.vehicle):
		var c: Dictionary = car_at[s.vehicle]
		if cars.has(s.vehicle):
			return {"pos": cars[s.vehicle].global_position, "what": "car"}
		return {"pos": door_to(c.place).get("pos", ground.spawn), "what": "door"}
	if s.has("place") and s.place != place:
		return {"pos": door_to(s.place).get("pos", ground.spawn), "what": "door"}
	match s["do"]:
		"get":
			for l in loot:
				if l.step:
					return {"pos": l.node.global_position, "what": "loot"}
		"defeat":
			for f in foes:
				if f.has_meta("step"):
					return {"pos": f.global_position, "what": "foe"}
		"talk", "deliver":
			if people.has(s.who):
				return {"pos": people[s.who].global_position, "what": "person"}
		"escape", "survive", "choose":
			return {}
	return {"pos": v3(s.pos), "what": "road" if s["do"] == "drive" else "spot"} if s.has("pos") else {}


func goal_text() -> String:
	var s := story.current_step()
	if s.is_empty():
		return ""
	if s.has("text"):
		return s.text
	var who: String = game.characters[s.who].name if s.has("who") else ""
	var item: String = game.items[s.item].name if s.has("item") else ""
	match s["do"]:
		"go":
			return Words.say("go_who", who) if who != "" else Words.say("go", s.get("name", Words.say("spot")))
		"talk":
			return Words.say("talk", who)
		"get":
			return Words.say("get", item) if int(s.count) == 1 else Words.say("get_many", [item, int(s.count) - left, int(s.count)])
		"deliver":
			return Words.say("deliver", [item, who])
		"drive":
			var car: String = game.vehicles[s.vehicle].name
			return Words.say("drive", [car, s.get("name", Words.say("spot"))]) if player.car and player.car.id == s.vehicle else Words.say("mount_on" if game.vehicles[s.vehicle].has("horse") else "drive_in", car)
		"defeat":
			return Words.say("defeat", [who, int(s.count) - left, int(s.count)])
		"escape":
			return Words.say("escape", who)
		"survive":
			return Words.say("survive", ceili(maxf(timer, 0)))
	return Words.say("choose")


func _physics_process(delta: float) -> void:
	if state != "play":
		return
	extra.each_frame(self, delta)
	prompt = _find_prompt() if can_act() else {}
	if not can_act():
		return
	if story.mission == "":
		_offer()
		return
	var s := story.current_step()
	if s.is_empty():
		return
	if timer > 0.0:
		timer -= delta
		if timer <= 0.0:
			if s["do"] == "survive":
				_step_done()
			else:
				fail("late")
			return
	if s.has("place") and s.place != place:
		return
	match s["do"]:
		"go":
			var there: Vector3 = people[s.who].global_position if s.has("who") and people.has(s.who) else v3(s.pos)
			if _near(there, Player.RULES.mission.go_car if player.car else Player.RULES.mission.go):
				say(s.get("say", []), _step_done)
		"drive":
			if player.car and player.car.id == s.vehicle and Vector2(player.car.global_position.x - s.pos[0], player.car.global_position.z - s.pos[2]).length() < Player.RULES.mission.drive:
				say(s.get("say", []), _step_done)
		"escape":
			var gap := 1e9
			for f in foes:
				if f.has_meta("step"):
					gap = minf(gap, f.global_position.distance_to(player.global_position))
			held = held + delta if gap > float(s.distance) else 0.0
			if held > Player.RULES.mission.escape:
				_step_done()


func _offer() -> void:      # missoes que comecam sozinhas ou ao chegar num ponto
	var list := story.open_missions()
	for m in list:
		if m.has("giver"):
			continue
		if not m.has("pos") or (m.place == place and _near(v3(m.pos), Player.RULES.mission.start)):
			_mission_begin(m.id)
			return
	if list.is_empty() and not ended:
		ended = true
		told.emit("ended", "")
		if not testing:
			hud.show_card(Words.say("the_end"), Words.say("ended"))


func _pace(delta: float) -> void:      # placa lenta: tira um efeito de cada vez, e por ultimo desenha com menos pontos
	pace = lerpf(pace, delta, 0.03)
	calm += delta
	if state != "play" or calm < 3.0 or pace < 0.021 or thrift >= 5:
		return
	calm = 0.0
	thrift += 1
	match thrift:
		1:      # a sombra desenha o lugar inteiro uma vez por faixa: e o mais caro
			sun.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_2_SPLITS
			sun.directional_shadow_max_distance = 120
		2:
			air.ssil_enabled = false
		3:
			air.ssao_enabled = false
		4, 5:
			get_viewport().scaling_3d_mode = Viewport.SCALING_3D_MODE_FSR
			get_viewport().scaling_3d_scale = 0.77 if thrift == 4 else 0.59


func _process(delta: float) -> void:
	if player == null or hud == null:
		return
	_pace(delta)
	hud.goal.text = goal_text()
	hud.clock.text = "%d:%02d" % [int(timer) / 60, int(timer) % 60] if timer > 0.0 else ""
	hud.money.text = Words.say("money", story.money)
	hud.life.max_value = player.full
	hud.life.value = player.health
	hud.hint.text = prompt.get("text", "")
	var t := target() if state == "play" else {}
	hud.point(player.eye, t.get("pos", Vector3.ZERO) + Vector3.UP * 2.0, not t.is_empty() and can_act())
	if rain:
		rain.global_position = player.global_position + Vector3.UP * 12
	for l in leaves:
		var near: bool = l.node.global_position.distance_to(player.global_position) < 2.3
		l.node.rotation.y = lerp_angle(l.node.rotation.y, l.shut + (l.open if near else 0.0), 1.0 - exp(-5.0 * delta))


func _unhandled_input(event: InputEvent) -> void:
	if state == "map" and (event.is_action_pressed("map") or event.is_action_pressed("pause")):
		state = "play"
		hud.large.visible = false
	elif event.is_action_pressed("map") and state == "play":
		state = "map"
		hud.large.visible = true
	elif event.is_action_pressed("pause") and state in ["play", "pause"]:
		if state == "play":
			state = "pause"
			hud.open_menu(game.title, "", ["resume", "save", "again", "quit"] if story.mission != "" else ["resume", "save", "quit"])
		else:
			_menu("resume")
	elif event.is_action_pressed("use"):
		use()
	elif event.is_action_pressed("jump") and not lines.is_empty():
		next_line()
	elif choosing and event is InputEventKey and event.pressed and event.keycode >= KEY_1 and event.keycode <= KEY_4:
		pick(event.keycode - KEY_1)


func _menu(what: String) -> void:
	hud.close_menu()
	match what:
		"new":
			start(false)
		"continue":
			start(true)
		"resume":
			state = "play"
		"save":
			state = "play"
			_save()
			hud.show_note(Words.say("saved"))
		"again":
			state = "play"
			if player.car:
				leave_car()
			_restart(story.mission)
		"quit":
			if state == "pause":
				_save()
			get_tree().quit()


func _save_path() -> String:
	return "user://%s.json" % Story.slug(game.title)


func _save() -> void:
	if testing:
		return
	var at := player.global_position
	var f := FileAccess.open(_save_path(), FileAccess.WRITE)
	if f:
		f.store_string(JSON.stringify({"story": story.to_data(), "taken": taken, "place": place, "chapter": get_meta("chapter", ""), "step": story.step, "at": [at.x, at.y, at.z]}))
