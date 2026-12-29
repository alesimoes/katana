extends "res://scripts/mover.gd"
# O jogador: camera em terceira pessoa, andar, correr, pular, bater ou usar a arma que carrega.

const WALK := 2.2
const RUN := 5.4

var main: Node
var health := 100.0
var full := 100.0
var hurt_at := -99.0
var clock := 0.0
var next_hit := 0.0
var car: Node3D
var arm := SpringArm3D.new()
var eye := Camera3D.new()
var pivot := Node3D.new()
var push := Vector3.ZERO      # o jogador automatico escreve aqui e em fast
var fast := false
var driven := false


func setup(game_node: Node) -> void:
	main = game_node
	full = float(info.get("health", 100))
	health = full
	add_child(pivot)
	pivot.top_level = true
	pivot.add_child(arm)
	arm.add_child(eye)
	arm.margin = 0.15
	var ball := SphereShape3D.new()
	ball.radius = 0.18
	arm.shape = ball
	arm.add_excluded_object(get_rid())
	eye.fov = 62
	eye.far = 6000
	eye.current = true
	look(rotation.y)


func look(yaw: float) -> void:
	pivot.rotation = Vector3(-0.18, yaw, 0)


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventMouseMotion and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED:
		pivot.rotation.y -= event.relative.x * 0.0026
		pivot.rotation.x = clampf(pivot.rotation.x - event.relative.y * 0.0022, -1.2, 0.5)


func _process(delta: float) -> void:
	var stick := Input.get_vector("look_left", "look_right", "look_up", "look_down")
	pivot.rotation.y -= stick.x * 2.6 * delta
	pivot.rotation.x = clampf(pivot.rotation.x - stick.y * 1.8 * delta, -1.2, 0.5)
	if car:
		var behind: float = car.global_rotation.y
		if car.linear_velocity.length() > 3.0:
			pivot.rotation.y = lerp_angle(pivot.rotation.y, behind, 1.0 - exp(-2.0 * delta))
	pivot.global_position = car.global_position + Vector3.UP * 1.6 if car else global_position + Vector3.UP * tall * 0.9
	arm.position = Vector3.ZERO if car else Vector3(0.35, 0, 0)
	arm.spring_length = 6.5 if car else 2.7


func _physics_process(delta: float) -> void:
	clock += delta
	if clock - hurt_at > 6.0:
		health = minf(full, health + 8.0 * delta)
	if car:
		global_position = car.global_position + Vector3.UP * 0.2
		return
	var dir := Vector3.ZERO
	var run := false
	var hop := 0.0
	if main.can_act():
		if driven:
			dir = push
			run = fast
		else:
			var v := Input.get_vector("left", "right", "forward", "back")
			dir = Basis(Vector3.UP, pivot.rotation.y) * Vector3(v.x, 0, v.y)
			run = Input.is_action_pressed("run")
			hop = 6.0 if Input.is_action_just_pressed("jump") else 0.0
			if Input.is_action_pressed("attack"):
				attack()
	walk(dir, RUN if run else WALK, delta, hop)
	if global_position.y < -60.0:
		main.fail("fell")


func weapon() -> Dictionary:      # a melhor que ele carrega; sem nenhuma, os punhos
	var best := {"damage": 12.0, "reach": 1.9}
	for i in main.story.items:
		var it: Dictionary = main.game.items.get(i, {})
		if it.get("kind", "") == "weapon" and int(main.story.items[i]) > 0 and float(it.get("damage", 25)) > best.damage:
			best = {"damage": float(it.get("damage", 25)), "reach": 2.4}
	return best


func attack() -> void:
	if clock < next_hit or car:
		return
	next_hit = clock + 0.55
	var w := weapon()
	var best: Node3D = null
	var near: float = w.reach
	for foe in main.foes:
		var d := global_position.distance_to(foe.global_position)
		if d < near:
			near = d
			best = foe
	if best:
		face(best.global_position, 1.0)
		best.hurt(w.damage, (best.global_position - global_position).normalized())


func hurt(damage: float) -> void:
	hurt_at = clock
	health -= damage
	if health <= 0.0:
		health = 0.0
		main.fail("down")
