extends Node
# Joga o jogo de verdade, com a fisica, os caminhos e as regras dele: anda, dirige, fala, luta e escolhe. Serve aos testes.

var main: Node
var choice := 0            # qual opcao escolher em cada decisao
var way := PackedVector3Array()
var leg := 0
var goal := Vector3.INF
var think := 0.0
var still := 0.0
var last := Vector3.ZERO
var back := 0.0
var spent := 0.0           # segundos de jogo no objetivo atual
var walked := 0.0


func _physics_process(delta: float) -> void:
	var p: Node = main.player
	p.driven = true
	p.push = Vector3.ZERO
	spent += delta
	think -= delta
	walked += p.global_position.distance_to(last) if p.global_position.distance_to(last) < 3.0 else 0.0
	if not main.lines.is_empty():
		main.next_line()
		return
	if main.choosing:
		main.pick(mini(choice, main.story.current_step().options.size() - 1))
		return
	if p.car:
		_drive(p, delta)
		last = p.global_position
		return
	var near_foe := _foe_near(p)
	p.rival = null
	var s: Dictionary = main.story.current_step()
	if s.get("do", "") == "escape":
		_away(p, near_foe)
	elif near_foe and p.global_position.distance_to(near_foe.global_position) < 6.0:
		_fight(p, near_foe)
	else:
		_travel(p, delta)
	last = p.global_position


func _foe_near(p: Node3D) -> Node3D:
	var best: Node3D = null
	for f in main.foes:
		if best == null or f.global_position.distance_to(p.global_position) < best.global_position.distance_to(p.global_position):
			best = f
	return best


func _fight(p: Node, foe: Node3D) -> void:      # bate e recua
	var d: Vector3 = foe.global_position - p.global_position
	d.y = 0
	if p.life and foe.life:      # luta com os mesmos golpes e a mesma cabeca dos inimigos
		p.rival = foe
		p.push = d.normalized()
		goal = Vector3.INF
		return
	if p.life:      # inimigo ainda sem modelo: o golpe simples precisa do alvo
		p.life.foe = foe
	p.attack()
	p.fast = true
	p.push = d.normalized() if d.length() > 1.5 and p.clock >= p.next_hit - 0.15 else -d.normalized() * 0.8
	goal = Vector3.INF


func _away(p: Node, foe: Node3D) -> void:
	if foe == null:
		return
	if think <= 0.0 or leg >= way.size():
		think = 6.0
		var best := -1.0
		var net: AStar3D = main.ground.feet
		var ids := net.get_point_ids()
		for k in 24:
			var q: Vector3 = net.get_point_position(ids[randi() % ids.size()])
			var gain := q.distance_to(foe.global_position) - 0.3 * q.distance_to(p.global_position)
			if gain > best:
				best = gain
				goal = q
		way = main.ground.way(p.global_position, goal)
		leg = 0
	p.fast = true
	p.push = _along(p.global_position, 0.6)


func _along(at: Vector3, reach: float) -> Vector3:
	while leg < way.size() and Vector2(way[leg].x - at.x, way[leg].z - at.z).length() < reach:
		leg += 1
	if leg >= way.size():
		return Vector3.ZERO
	var d := way[leg] - at
	d.y = 0
	return d.normalized()


func _travel(p: Node, delta: float) -> void:
	var t: Dictionary = main.target()
	if t.is_empty():
		return
	if main.prompt.get("do", "") in {"door": ["door"], "person": ["talk", "mission"], "car": ["car"], "loot": ["take"]}.get(t.what, []):
		var pr: Dictionary = main.prompt
		if pr.do != "car" or pr.car.id == main.story.current_step().get("vehicle", ""):
			main.use()
			goal = Vector3.INF
			return
	if goal.distance_to(t.pos) > 1.0 or think <= 0.0 or leg >= way.size():
		goal = t.pos
		think = 4.0
		way = main.ground.way(p.global_position, goal)
		leg = 0
	p.fast = true
	p.push = _along(p.global_position, 0.3)
	if p.push == Vector3.ZERO:      # no fim da malha: vai reto
		var d: Vector3 = goal - p.global_position
		d.y = 0
		p.push = d.normalized() if d.length() > 0.4 else Vector3.ZERO
	still = still + delta if p.global_position.distance_to(last) < 0.01 else 0.0
	if still > 0.8:      # preso numa quina: passo de lado
		p.push = p.push.rotated(Vector3.UP, 1.3 if randf() < 0.5 else -1.3)
		if still > 1.2:
			still = 0.0
			think = 0.0


func _drive(p: Node, delta: float) -> void:
	var c: Node3D = p.car
	var s: Dictionary = main.story.current_step()
	c.gas = 0.0
	c.turn = 0.0
	c.brakes = 0.0
	if s.get("do", "") != "drive" or c.id != s.vehicle:      # nao precisa mais do carro
		c.brakes = 1.0
		if c.linear_velocity.length() < 2.0:
			main.leave_car()
			goal = Vector3.INF
		return
	var to := Vector3(s.pos[0], s.pos[1], s.pos[2])
	if goal != to or think <= 0.0:
		goal = to
		think = 5.0
		way = main.ground.way(c.global_position, to, true)
		leg = 0
	var v: float = c.speed_ahead()
	var ahead := clampf(absf(v) * 0.7, 3.0, 9.0)
	while leg < way.size() - 1 and Vector2(way[leg].x - c.global_position.x, way[leg].z - c.global_position.z).length() < ahead:
		leg += 1
	if way.is_empty():
		return
	var local: Vector3 = c.global_transform.affine_inverse() * way[leg]
	var angle := atan2(-local.x, -local.z)
	if back > 0.0:
		back -= delta
		c.gas = -0.7
		c.turn = -signf(angle)
		return
	var want := clampf(11.0 - absf(angle) * 12.0, 2.5, 11.0)
	c.gas = clampf((want - v) * 0.5, 0.0, 1.0)
	c.brakes = clampf((v - want - 1.0) * 0.4, 0.0, 1.0)
	c.turn = clampf(angle * 2.2, -1, 1)
	still = still + delta if absf(v) < 0.4 else 0.0
	if still > 1.5 or absf(angle) > 2.0:
		still = 0.0
		back = 1.3
