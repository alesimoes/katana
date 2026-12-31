extends "res://scripts/mover.gd"
# Uma pessoa do jogo: parada (olha para quem chega), passeando, ou atras do jogador.

var main: Node
var mode := "stand"
var health := 60.0
var damage := 8.0
var speed := 4.2
var way := PackedVector3Array()
var leg := 0
var think := 0.0
var swing := -1.0
var home := Vector3.ZERO
var down := false


func setup(game_node: Node, what: String) -> void:
	main = game_node
	mode = what
	health = float(info.get("health", 60))
	damage = float(info.get("damage", 8))
	home = global_position
	if life:
		life.side = "foe" if mode == "hunt" else ""
		life.scale_ = damage / 12.0


func _physics_process(delta: float) -> void:
	if down:
		if life:      # cai ate o fim
			walk(Vector3.ZERO, 0, delta)
		return
	var who: Node3D = main.player
	var gap := global_position.distance_to(who.global_position)
	if gap > 90.0:      # longe: nada para calcular
		return
	think -= delta
	if not main.can_act():
		walk(Vector3.ZERO, 0, delta)
		if gap < 4.0:
			face(who.global_position, delta)
		return
	if mode == "hunt":
		_hunt(who, gap, delta)
	elif mode == "stroll":
		if think <= 0.0 and leg >= way.size():
			think = randf_range(2.0, 9.0)
			way = main.ground.way(global_position, home + Vector3(randf_range(-18, 18), 0, randf_range(-18, 18)))
			leg = 0
		walk(_along(), 1.3, delta)
	else:
		walk(Vector3.ZERO, 0, delta)
		if gap < 5.0:
			face(who.global_position, delta)


func _along() -> Vector3:
	while leg < way.size() and Vector2(way[leg].x - global_position.x, way[leg].z - global_position.z).length() < 0.35:
		leg += 1
	if leg >= way.size():
		return Vector3.ZERO
	var d := way[leg] - global_position
	d.y = 0
	return d.normalized()


func _hunt(who: Node3D, gap: float, delta: float) -> void:
	if life and who.life:
		if think <= 0.0 or leg >= way.size():
			way = main.ground.way(global_position, who.global_position)
			leg = mini(1, way.size())
			think = 0.4
		var plan: Array = life.fight(who, gap, speed, delta, _along() if gap > 2.5 else (who.global_position - global_position).normalized() * Vector3(1, 0, 1))
		walk(plan[0], plan[1], delta)
		return
	if swing >= 0.0:      # o golpe demora: da tempo de sair de perto
		swing -= delta
		walk(Vector3.ZERO, 0, delta)
		if swing < 0.0 and gap < 2.0 and (who.car == null or who.car.has_method("dismount")):
			who.hurt(damage)
			swing = -1.0
			think = 0.9
		return
	if gap < 1.5 and think <= 0.0:
		swing = 0.4
		return
	if think <= 0.0 or leg >= way.size():
		way = main.ground.way(global_position, who.global_position)
		leg = mini(1, way.size())
		think = 0.4
	var dir := _along() if gap > 2.5 else Vector3(who.global_position.x - global_position.x, 0, who.global_position.z - global_position.z).normalized()
	walk(dir if gap > 1.2 else Vector3.ZERO, speed, delta)


func hurt(amount: float, from: Vector3) -> void:
	if down:
		return
	health -= amount
	pushed = from * 2.0
	if mode != "hunt":
		mode = "hunt"
	_check()


func wound(amount: float) -> void:      # o corpo ja reagiu (life.take)
	if not down:
		health -= amount
		_check()


func _check() -> void:
	if health > 0.0:
		return
	down = true
	collision_layer = 0
	main.foe_down(self)
	if life:
		life.die()
		get_tree().create_timer(6.0, false, true).timeout.connect(queue_free)
	elif model:
		var t := create_tween()
		t.tween_property(model, "rotation:x", -PI / 2, 0.5)
		t.tween_interval(4.0)
		t.tween_callback(queue_free)
	else:
		queue_free()
