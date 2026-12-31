extends "res://scripts/mover.gd"
# O jogador: camera em terceira pessoa, andar, correr, pular, bater ou usar a arma que carrega.

const Words := preload("res://scripts/words.gd")
static var WALK: float = RULES.move.walk
static var RUN: float = RULES.move.run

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
var learned := false          # ja usou uma arma: a dica dos botoes nao volta
var taught := -99.0
var rival: Node3D             # com quem o jogador automatico luta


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
	if life:
		life.keys()
		life.side = "player"
		life.did.connect(_noted)


func _noted(what: String) -> void:
	if driven:
		return
	if what == "equip" and life.then == "":
		main.hud.show_note(Words.say("weapon", life.label(main.game.language)))
		_teach()
	elif what in ["attack", "shoot"] and not life.held.is_empty():
		learned = true
		main.hud.hide_tip()


func _teach() -> void:      # a primeira arma na mao: que botao faz o que. Volta diante de um inimigo enquanto ele nao tiver atacado
	if learned or life.held.is_empty() or clock - taught < 20.0:
		return
	taught = clock
	main.hud.show_tip(Words.say("tip_ranged" if life.ranged() else "tip_melee", life.label(main.game.language)))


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
		if car.linear_velocity.length() > 3.0 and not (life and life.state == "aim"):
			pivot.rotation.y = lerp_angle(pivot.rotation.y, behind, 1.0 - exp(-2.0 * delta))
	var horse := car != null and car.has_method("dismount")
	pivot.global_position = car.global_position + Vector3.UP * (2.15 * car.k if horse else 1.6) if car else global_position + Vector3.UP * tall * 0.9
	arm.position = Vector3.ZERO if car else Vector3(0.35, 0, 0)
	arm.spring_length = 4.6 if horse else 6.5 if car else 2.7


func _physics_process(delta: float) -> void:
	clock += delta
	if clock - hurt_at > RULES.player.heal_after:
		health = minf(full, health + RULES.player.heal * delta)
	if car and car.has_method("dismount"):      # horse.gd leva o corpo
		if life:
			life.carried(main.story.items, main.game.items)
		return
	if car:
		global_position = car.global_position + Vector3.UP * 0.2
		return
	var dir := Vector3.ZERO
	var run := false
	var hop := 0.0
	var pace := 0.0
	if life:
		life.carried(main.story.items, main.game.items)
	if main.can_act():
		if driven and life and rival and is_instance_valid(rival) and rival.life:
			var plan: Array = life.fight(rival, global_position.distance_to(rival.global_position), RUN, delta, push)
			dir = plan[0]
			pace = plan[1]
		elif driven:
			dir = push
			run = fast
		else:
			var v := Input.get_vector("left", "right", "forward", "back")
			dir = Basis(Vector3.UP, pivot.rotation.y) * Vector3(v.x, 0, v.y)
			run = Input.is_action_pressed("run")
			hop = RULES.move.jump if Input.is_action_just_pressed("jump") else 0.0
			if life:
				_orders(dir)
			elif Input.is_action_pressed("attack"):
				attack()
	walk(dir, pace if pace > 0.0 else RUN if run else WALK, delta, hop)
	if global_position.y < -60.0:
		main.fail("fell")


func _orders(dir: Vector3) -> void:      # os botoes de quem luta de verdade
	life.foe = _ahead(6.0)
	if life.foe:
		_teach()
	var at := looks_at()
	if life.ranged():      # segura para mirar, solta para guardar; o clique dispara
		life.aim(Input.is_action_pressed("block") or Input.is_action_pressed("attack"), at)
		if Input.is_action_pressed("attack"):
			life.shoot()
	else:
		life.goal = at
		life.block(Input.is_action_pressed("block"))
		if Input.is_action_just_pressed("attack"):
			attack()
		if Input.is_action_just_pressed("heavy"):
			life.attack(true)
		if Input.is_action_just_pressed("throw"):
			life.throw()
	if life.state == "block":
		face(life.foe.global_position if life.foe else global_position - Basis(Vector3.UP, pivot.rotation.y).z, 0.05)
	if Input.is_action_just_pressed("dodge"):
		var side := Input.get_axis("left", "right")      # so A ou D: rola de lado
		life.dodge(dir, signf(side) if absf(side) > 0.5 and absf(side) > absf(Input.get_axis("forward", "back")) * 1.5 else 0.0)
	if Input.is_action_just_pressed("crouch"):
		life.crouch(not life.crouched)
	if Input.is_action_just_pressed("weapon"):
		life.next_weapon()


func looks_at() -> Vector3:      # o ponto do mundo no meio da tela
	var far := eye.global_position - eye.global_basis.z * 60.0
	var q := PhysicsRayQueryParameters3D.create(eye.global_position, far, 0xffffffff, [get_rid(), car.get_rid()] if car else [get_rid()])
	var hit := get_world_3d().direct_space_state.intersect_ray(q)
	return hit.position if not hit.is_empty() else far


func _ahead(far: float) -> Node3D:      # o inimigo mais perto, contando mais o que esta para onde a camera olha
	var best: Node3D = null
	var near := far
	var front := -Basis(Vector3.UP, pivot.rotation.y).z
	for foe in main.foes:
		var d: Vector3 = foe.global_position - global_position
		var cost := d.length() * (1.4 - 0.4 * d.normalized().dot(front))
		if cost < near and not foe.down:
			near = cost
			best = foe
	return best


func wound(damage: float) -> void:
	hurt(damage)


func weapon() -> Dictionary:      # a melhor que ele carrega; sem nenhuma, os punhos
	var best := {"damage": RULES.player.fists, "reach": 1.9}
	for i in main.story.items:
		var it: Dictionary = main.game.items.get(i, {})
		if it.get("kind", "") == "weapon" and int(main.story.items[i]) > 0 and float(it.get("damage", 25)) > best.damage:
			best = {"damage": float(it.get("damage", 25)), "reach": 2.4}
	return best


func attack() -> void:
	if car:
		return
	if life and (life.foe == null or life.foe.life):
		life.attack(false)
		return
	if clock < next_hit:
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
	if health <= 0.0:
		return
	hurt_at = clock
	health -= damage
	if health <= 0.0:
		health = 0.0
		if life:      # cai antes de a missao recomecar
			life.die()
			get_tree().create_timer(RULES.player.fallen, false, true).timeout.connect(func(): if health <= 0.0: main.fail("down"))
		else:
			main.fail.call_deferred("down")
