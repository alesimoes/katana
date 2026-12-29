extends Node3D
# Flecha, virote, faca ou lanca no ar: gravidade, resistencia do ar, e fica presa onde bate.

const Life := preload("res://scripts/life.gd")

var owner_life: Node
var data := {}
var power := 1.0
var speed := Vector3.ZERO
var flying := false
var age := 0.0
var turn := 0.0
var first := 1.0


# a velocidade de saida que acerta `to`: a mais rasa das duas parabolas; longe demais, 45 graus
static func lob(from: Vector3, to: Vector3, v: float, g: float) -> Vector3:
	var d := to - from
	var flat := Vector3(d.x, 0, d.z)
	var x := maxf(flat.length(), 0.01)
	var k := v * v * v * v - g * (g * x * x + 2.0 * d.y * v * v)
	var a := atan2(v * v - sqrt(k), g * x) if k > 0.0 and g > 0.01 else (PI / 4.0 if g > 0.01 else atan2(d.y, x))
	return (flat / x * cos(a) + Vector3.UP * sin(a)) * v


func launch(from: Vector3, v: Vector3, model: String) -> void:
	global_position = from
	speed = v
	first = maxf(v.length(), 0.1)
	flying = true
	if model != "" and ResourceLoader.exists(model):
		add_child(load(model).instantiate())
	_point(0.0)


func _point(delta: float) -> void:      # a ponta do modelo e +Y
	turn += float(data.get("spin", 0.0)) * delta
	var y := speed.normalized()
	var x := y.cross(Vector3.UP)
	x = x.normalized() if x.length() > 0.01 else Vector3.RIGHT
	global_basis = Basis(x, y, x.cross(y)) * Basis(Vector3.RIGHT, turn)


func _physics_process(delta: float) -> void:
	age += delta
	if age > Life.R.shot.life:
		queue_free()
	if not flying:
		return
	var from := global_position
	speed += (Vector3.DOWN * float(data.get("gravity", 9.8)) - speed * speed.length() * float(data.get("drag", 0.0))) * delta
	var to := from + speed * delta
	var end := to
	var wall := {}
	var skip: Array[RID] = []
	for n in Life.everyone:
		if is_instance_valid(n) and n.body:
			skip.append(n.body.get_rid())
	var q := PhysicsRayQueryParameters3D.create(from, to)
	q.exclude = skip
	wall = get_world_3d().direct_space_state.intersect_ray(q)
	if not wall.is_empty():
		end = wall.position
	for n in Life.everyone:
		if not is_instance_valid(n) or n == owner_life or not n.alive() or (is_instance_valid(owner_life) and not owner_life.against(n)):
			continue
		var s: PackedVector3Array = n.shape()
		for k in 2:
			var near := Geometry3D.get_closest_points_between_segments(from, end, s[k], s[k + 1])
			if near[0].distance_to(near[1]) < Life.R.hit.body + Life.R.shot.width:
				var way := Vector3(speed.x, 0, speed.z).normalized()
				var head: bool = near[1].distance_to(s[2]) < Life.R.shot.head_near
				var hurt: float = float(data.get("damage", 20)) * power * (speed.length() / first) * (Life.R.shot.head if head else 1.0)
				var hit := {"level": "high" if head else "mid", "push": Life.R.shot.push, "stun": Life.R.shot.stun}
				if is_instance_valid(owner_life):
					owner_life._hurt(n, hurt, way, hit)
				else:
					n.body.wound(n.take(hurt, way, hit, null))
				_stick(near[0], n.body)
				return
	if not wall.is_empty():
		_stick(end, wall.collider if wall.collider is Node3D else null)
		return
	global_position = to
	_point(delta)


func _stick(at: Vector3, on: Node3D) -> void:
	flying = false
	global_position = at
	_point(0.0)
	if on:
		reparent.call_deferred(on)
