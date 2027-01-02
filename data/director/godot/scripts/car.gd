extends VehicleBody3D
# Um veiculo dirigivel. Rodas, medidas e massa vem do modelo (data/game.json); frente em -Z, como nos arquivos do estudio.

const Far := preload("res://scripts/far.gd")      # as copias leves, de longe

var id := ""
var info := {}
var rider: Node3D
var gas := 0.0
var turn := 0.0
var brakes := 0.0
var top := 38.0      # m/s
var lamps: Array[Node3D] = []


static func v3(a: Array) -> Vector3:
	return Vector3(a[0], a[1], a[2])


func build(key: String, data: Dictionary, show_model: bool) -> void:
	id = key
	info = data
	name = key
	var low := v3(data.low)
	var high := v3(data.high)
	var size := high - low
	var radius := float(data.radius)
	mass = float(data.mass)
	center_of_mass_mode = RigidBody3D.CENTER_OF_MASS_MODE_CUSTOM
	center_of_mass = Vector3((low.x + high.x) / 2, low.y + radius * 1.1, (low.z + high.z) / 2)
	_hull(low, high, radius)
	_box(Vector3(size.x * 0.76, size.y * 0.36, size.z * 0.5), Vector3((low.x + high.x) / 2, high.y - size.y * 0.19, (low.z + high.z) / 2 + size.z * 0.04))
	var scene: Node3D = null
	var path := "res://assets/%s.glb" % key
	if show_model and data.get("model", false) and ResourceLoader.exists(path):
		scene = load(path).instantiate()
		add_child(scene)
		Far.attach(scene)      # antes de as rodas sairem dele
	for key2 in data.wheels:
		var at := v3(data.wheels[key2])
		var w := VehicleWheel3D.new()
		w.name = key2
		w.wheel_radius = radius
		w.wheel_rest_length = 0.16
		w.suspension_travel = 0.18
		w.suspension_stiffness = 42.0
		w.suspension_max_force = mass * 12.0
		w.damping_compression = 2.2
		w.damping_relaxation = 3.4
		w.wheel_friction_slip = 2.6
		w.wheel_roll_influence = 0.05
		w.use_as_steering = key2.ends_with("f")
		w.use_as_traction = true
		w.position = at + Vector3.UP * 0.16
		add_child(w)
		if scene:
			var skin := scene.find_child(key2, true, false) as Node3D
			if skin:      # a roda do modelo passa a girar com a da fisica
				skin.get_parent().remove_child(skin)
				skin.owner = null
				w.add_child(skin)
				skin.transform = Transform3D.IDENTITY
		elif show_model:
			_wheel_shape(w, radius)
	if show_model:
		if scene == null:
			_body_shape(size, (low + high) / 2, radius)
		for side in [-0.32, 0.32]:
			var lamp := SpotLight3D.new()
			lamp.position = Vector3(size.x * side, low.y + size.y * 0.45, low.z - 0.05)
			lamp.spot_range = 45
			lamp.spot_angle = 32
			lamp.light_energy = 14
			lamp.visible = false
			add_child(lamp)
			lamps.append(lamp)


func _hull(low: Vector3, high: Vector3, radius: float) -> void:      # as pontas sobem, como num carro de verdade: ele entra em rampa e guia sem encalhar
	var points := PackedVector3Array()
	var mid := (low + high) / 2
	var half := (high - low) / 2
	var belly := low.y + radius * 0.85
	var nose := low.y + radius * 1.75
	var top := maxf(nose + 0.1, low.y + radius * 0.8 + half.y * 0.84)
	for x in [mid.x - half.x * 0.94, mid.x + half.x * 0.94]:
		for k in [-1.0, 1.0]:
			points.append(Vector3(x, belly, mid.z + half.z * 0.55 * k))
			points.append(Vector3(x, nose, mid.z + half.z * 0.98 * k))
			points.append(Vector3(x, top, mid.z + half.z * 0.98 * k))
	var shape := ConvexPolygonShape3D.new()
	shape.points = points
	var node := CollisionShape3D.new()
	node.shape = shape
	add_child(node)


func _box(size: Vector3, at: Vector3) -> void:
	var shape := BoxShape3D.new()
	shape.size = size
	var node := CollisionShape3D.new()
	node.shape = shape
	node.position = at
	add_child(node)


func _paint(c: Color) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.albedo_color = c
	m.roughness = 0.6
	return m


func _body_shape(size: Vector3, mid: Vector3, radius: float) -> void:      # forma lisa enquanto o modelo nao existe
	for part in [[Vector3(size.x, size.y * 0.4, size.z), radius * 0.7 + size.y * 0.2], [Vector3(size.x * 0.84, size.y * 0.36, size.z * 0.5), size.y * 0.82]]:
		var mesh := BoxMesh.new()
		mesh.size = part[0]
		mesh.material = _paint(Color(0.32, 0.36, 0.42))
		var node := MeshInstance3D.new()
		node.mesh = mesh
		node.position = Vector3(mid.x, part[1], mid.z)
		add_child(node)


func _wheel_shape(w: Node3D, radius: float) -> void:
	var mesh := CylinderMesh.new()
	mesh.top_radius = radius
	mesh.bottom_radius = radius
	mesh.height = 0.22
	mesh.material = _paint(Color(0.05, 0.05, 0.05))
	var node := MeshInstance3D.new()
	node.mesh = mesh
	node.rotation.z = PI / 2
	w.add_child(node)


func speed_ahead() -> float:
	return -linear_velocity.dot(global_basis.z)


func _physics_process(delta: float) -> void:
	if rider == null:
		engine_force = 0
		brake = mass * 0.02
		steering = 0
		return
	if not rider.driven:
		var mine: bool = rider.main.can_act()
		gas = Input.get_axis("back", "forward") if mine else 0.0
		turn = Input.get_axis("right", "left") if mine else 0.0
		brakes = 1.0 if Input.is_action_pressed("jump") or not mine else 0.0
	var v := speed_ahead()
	var against := gas * v < -1.0
	# o motor desta classe empurra para +Z quando a forca e positiva, e a frente aqui e -Z
	engine_force = 0.0 if against or (v > top and gas > 0) or (v < -9.0 and gas < 0) else -gas * mass * 5.0 / 4.0
	brake = mass * (0.035 if against else 0.03 * brakes) + (mass * 0.0015 if absf(gas) < 0.05 else 0.0)
	var most := lerpf(0.62, 0.12, clampf(v / 30.0, 0, 1))
	steering = move_toward(steering, turn * most, 1.8 * delta)
	if global_position.y < -60.0:
		rider.main.car_home(self)


func upright() -> void:      # capotado: volta para as rodas
	if global_basis.y.y < 0.4:
		var yaw := global_rotation.y
		global_transform = Transform3D(Basis(Vector3.UP, yaw), global_position + Vector3.UP * 0.8)
		linear_velocity = Vector3.ZERO
		angular_velocity = Vector3.ZERO


func lights(on: bool) -> void:
	for l in lamps:
		l.visible = on
