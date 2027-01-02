extends CharacterBody3D
# Alguem que anda: corpo, degraus, modelo e animacao. Frente do no: -Z.

static var RULES: Dictionary = JSON.parse_string(FileAccess.get_file_as_string("res://data/rules.json"))      # as regras, iguais em todo motor
static var STEP: float = RULES.move.step
const Sway := preload("res://scripts/sway.gd")      # capa, saia e cabelo que balancam
const Far := preload("res://scripts/far.gd")      # as copias leves, de longe

var id := ""
var info := {}
var tall := 1.75
var model: Node3D
var anim: AnimationPlayer
var clips := {}
var pushed := Vector3.ZERO
var life: Node            # movimento e luta (scripts/life.gd), se o projeto tem; sem ele, andar e um golpe simples


func build(key: String, data: Dictionary, show_model: bool, look := "", body := {}) -> void:      # look, body: qual dos corpos do grupo (bandido_2); na historia ele continua sendo key
	id = key
	info = data
	name = key
	if look == "":
		look = key
		body = data
	tall = clampf(float(body.get("tall", 1.75)), 0.6, 2.6)
	var shape := CapsuleShape3D.new()
	shape.radius = RULES.move.radius
	shape.height = tall
	var node := CollisionShape3D.new()
	node.shape = shape
	node.position.y = tall / 2.0
	add_child(node)
	floor_snap_length = 0.45
	floor_max_angle = deg_to_rad(RULES.move.slope)
	if show_model:
		_show(look, body)
	if ResourceLoader.exists("res://scripts/life.gd") and FileAccess.file_exists("res://data/motion/%s.json" % look):
		life = load("res://scripts/life.gd").new()
		add_child(life)
		if not life.setup(self, look, model):
			life.queue_free()
			life = null
	if model and life == null:
		Sway.attach(model, self)


func _show(key: String, data: Dictionary) -> void:
	var path := "res://assets/%s.glb" % key
	if data.get("model", false) and ResourceLoader.exists(path):
		model = load(path).instantiate()
		model.rotation.y = PI      # um modelo de pessoa olha para +Z
		add_child(model)
		Far.attach(model)
		_find_clips(model)
	else:
		_stand_in(String(data.get("name", key)), data.get("role", "") == "enemy")


func _stand_in(label: String, bad: bool) -> void:      # forma lisa no lugar do modelo que ainda nao foi feito
	model = Node3D.new()
	add_child(model)
	var mesh := CapsuleMesh.new()
	mesh.radius = 0.28
	mesh.height = tall
	var skin := StandardMaterial3D.new()
	skin.albedo_color = Color(0.55, 0.3, 0.28) if bad else Color(0.5, 0.55, 0.62)
	skin.roughness = 0.9
	mesh.material = skin
	var node := MeshInstance3D.new()
	node.mesh = mesh
	node.position.y = tall / 2.0
	model.add_child(node)
	var text := Label3D.new()
	text.text = label
	text.billboard = BaseMaterial3D.BILLBOARD_ENABLED
	text.font_size = 40
	text.pixel_size = 0.004
	text.position.y = tall + 0.25
	model.add_child(text)


func _find_clips(root: Node) -> void:
	for node in root.find_children("*", "AnimationPlayer", true, false):
		anim = node
		for clip in anim.get_animation_list():
			for want in ["idle", "walk", "run"]:
				if want in clip.to_lower() and not clips.has(want):
					clips[want] = clip
					anim.get_animation(clip).loop_mode = Animation.LOOP_LINEAR
	_animate(0.0)


func _animate(speed: float) -> void:
	if life:
		life.show_pose()
		return
	if anim == null or clips.is_empty():
		return
	var want := "idle" if speed < 0.2 else ("run" if speed > 3.2 and clips.has("run") else "walk")
	if not clips.has(want):
		return
	if anim.current_animation != clips[want]:
		anim.play(clips[want], 0.2)
	anim.speed_scale = 1.0 if want == "idle" else clampf(speed / (1.4 if want == "walk" else 4.5), 0.6, 1.6)


# dir: para onde, no chao, de tamanho 0 a 1
func walk(dir: Vector3, speed: float, delta: float, hop := 0.0) -> void:
	var free_turn := true
	var ease_: float = 1.0 - exp(-RULES.move.ease * delta)
	if life:
		var now: Array = life.tick(dir, speed, delta)
		dir = now[0]
		speed = now[1]
		free_turn = now[2]
		if life.busy():
			ease_ = 1.0
			hop = 0.0
	var want := dir * speed
	velocity.x = lerpf(velocity.x, want.x, ease_) + pushed.x
	velocity.z = lerpf(velocity.z, want.z, ease_) + pushed.z
	pushed = pushed.move_toward(Vector3.ZERO, RULES.move.push_fade * delta)
	velocity.y = hop if hop > 0.0 and is_on_floor() else velocity.y - RULES.move.gravity * delta
	if free_turn and dir.length() > 0.1:
		rotation.y = lerp_angle(rotation.y, atan2(-dir.x, -dir.z), 1.0 - exp(-RULES.move.turn * delta))
	_climb(delta)
	move_and_slide()
	_animate(Vector2(velocity.x, velocity.z).length())


# degrau: sobe, avanca e desce; so vale se ha chao firme la em cima
func _climb(delta: float) -> void:
	var flat := Vector3(velocity.x, 0, velocity.z) * delta
	var wall := KinematicCollision3D.new()
	if not is_on_floor() or flat.length() < 0.002 or not test_move(global_transform, flat.normalized() * (flat.length() + 0.02), wall):
		return
	if wall.get_normal().y > cos(floor_max_angle):      # rampa: move_and_slide ja sobe. Tratada como degrau, cada quadro empurrava 16 cm e subir ficava muito mais rapido
		return
	var up := Vector3.UP * STEP
	var to := global_transform
	if test_move(to, up):
		return
	to.origin += up
	var ahead := flat.normalized() * maxf(flat.length(), 0.16)
	if test_move(to, ahead):
		return
	to.origin += ahead
	var hit := KinematicCollision3D.new()
	if test_move(to, -up, hit) and hit.get_normal().y > 0.4:
		to.origin += hit.get_travel()
		if to.origin.y > global_position.y + 0.02:
			global_transform = to


func face(p: Vector3, delta: float) -> void:
	var d := p - global_position
	if Vector2(d.x, d.z).length() > 0.1:
		rotation.y = lerp_angle(rotation.y, atan2(-d.x, -d.z), 1.0 - exp(-6.0 * delta))
