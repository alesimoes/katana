extends SceneTree
# Rola tanto para a esquerda quanto para a direita, tambem numa rampa, e anda na velocidade pedida ao subir rampa e degrau? Chao vazio, sem tela, so texto. Dentro de um projeto com life.gd, mover.gd e uma pessoa em data/motion:
#   godot --headless --fixed-fps 60 --path <jogo> --script <este arquivo> -- <pessoa>

const Mover := preload("res://scripts/mover.gd")

class Fighter extends "res://scripts/mover.gd":
	var want := Vector3.ZERO
	var pace := 0.0
	func wound(_x: float) -> void:
		pass
	func _physics_process(delta: float) -> void:
		walk(want, pace, delta)

var bad := 0


func go(id: String, yaw: float, side: float, speed: float, tilt: float, wall: float) -> float:      # quanto andou para o lado pedido
	var world := Node3D.new()
	root.add_child(world)
	var ground := StaticBody3D.new()
	var shape := CollisionShape3D.new()
	shape.shape = WorldBoundaryShape3D.new()
	ground.add_child(shape)
	ground.rotation.z = tilt
	world.add_child(ground)
	var right := Basis(Vector3.UP, yaw).x
	if wall > 0.0:      # algo parado do lado para onde ele rola
		var box := StaticBody3D.new()
		var s := CollisionShape3D.new()
		s.shape = CylinderShape3D.new()
		s.shape.radius = 0.3
		s.shape.height = 2.0
		box.add_child(s)
		world.add_child(box)
		box.position = right * side * wall + Vector3.UP
	var f := Fighter.new()
	f.build(id, {"model": false}, false)
	world.add_child(f)
	f.rotation.y = yaw
	for i in 30:
		await physics_frame
	f.want = right * side
	f.pace = speed
	for i in 25 if speed > 2.0 else 2:
		await physics_frame
	var at := f.global_position
	f.life.stamina = 100.0
	f.life.dodge(right * side, side)
	var clip: String = f.life.act
	f.want = Vector3.ZERO
	for i in 75:
		await physics_frame
	var went: float = (f.global_position - at).dot(right) * side
	print("  yaw %4.0f  %s  %s  tilt %3.0f  %s  %.2f m" % [rad_to_deg(yaw), clip, "running" if speed > 2.0 else "standing", rad_to_deg(tilt), "blocked at %.1f m" % wall if wall > 0.0 else "clear", went])
	world.queue_free()
	await process_frame
	return went


func up(id: String, tilt: float, step: float) -> Vector3:      # anda 2 s a 1,7 m/s para +X, rampa acima ou com um degrau a 1 m
	var world := Node3D.new()
	root.add_child(world)
	for i in 2 if step > 0.0 else 1:
		var ground := StaticBody3D.new()
		var shape := CollisionShape3D.new()
		shape.shape = BoxShape3D.new()
		shape.shape.size = Vector3(60, 2, 20)
		ground.add_child(shape)
		world.add_child(ground)
		ground.rotation.z = tilt
		ground.position = Vector3(31, step - 1.0, 0) if i else Vector3(sin(tilt), -cos(tilt), 0)
	var f := Fighter.new()
	f.build(id, {"model": false}, false)
	world.add_child(f)
	for i in 30:
		await physics_frame
	var at := f.global_position
	f.want = Vector3.RIGHT
	f.pace = 1.7
	for i in 120:
		await physics_frame
	var went := f.global_position - at
	world.queue_free()
	await process_frame
	return went


func _initialize() -> void:
	await process_frame
	var id: String = OS.get_cmdline_user_args()[0]
	for c in [[0.0, 1.4, 0.0, 0.0], [PI / 2, 1.4, 0.0, 0.0], [0.0, 4.5, 0.0, 0.0], [0.0, 1.4, 0.21, 0.0], [0.0, 1.4, 0.0, 2.2]]:
		var l: float = await go(id, c[0], -1.0, c[1], c[2], c[3])
		var r: float = await go(id, c[0], 1.0, c[1], c[2], c[3])
		var same := absf(l - r) < (0.05 if c[2] == 0.0 else 0.25)
		bad += int(not same)
		print("%s left %.2f m, right %.2f m" % ["ok  " if same else "FAIL", l, r])
	for c in [[0.0, 0.0, "flat"], [0.21, 0.0, "ramp of 12 degrees"], [0.44, 0.0, "ramp of 25 degrees"], [0.0, 0.15, "step of 15 cm"], [0.0, 0.35, "step of 35 cm"]]:
		var w: Vector3 = await up(id, c[0], c[1])
		var good := w.x > 2.3 and w.x < 3.7 and absf(w.y - (c[1] if c[1] > 0.0 else w.x * tan(c[0]))) < 0.06
		bad += int(not good)
		print("%s walks 2 s, %s: %.2f m ahead, %.2f m up" % ["ok  " if good else "FAIL", c[2], w.x, w.y])
	print("rolls: %s" % ("FAILED" if bad else "ok"))
	quit(1 if bad else 0)
